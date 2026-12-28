//! Faceplate optics. No OS or GPU code here.
#ifndef CRTME_CORE_GLASS_H
#define CRTME_CORE_GLASS_H
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "core/tube.h"

namespace crt
{

    inline constexpr double kPi = 3.14159265358979323846;

    //! Fraction of unpolarised light reflected going from glass (index n) into air.
    inline double glassToAirReflectance( double theta, double n )
    {
        const double sinOut = n * std::sin( theta );
        if ( sinOut >= 1.0 )
        {
            return 1.0; // total internal reflection
        }
        const double in  = std::cos( theta );
        const double out = std::sqrt( 1.0 - sinOut * sinOut );
        const double s   = ( n * in - out ) / ( n * in + out );
        const double p   = ( n * out - in ) / ( n * out + in );
        return 0.5 * ( s * s + p * p );
    }

    //! Halation: light leaving the phosphor, reflected by the front surface, landing back on
    //! the phosphor and scattering toward the viewer, as a fraction of the light that left
    //! directly. The first bounce of a flat slab; later bounces are about 1% of this one.
    struct HalationKernel
    {
        int                m_radius = 0;    //!< in texels, each side of the centre
        std::vector<float> m_value;         //!< one quadrant, (radius + 1)^2, indexed |dy|, |dx|
        double             m_total     = 0; //!< energy inside the kernel
        double             m_truncated = 0; //!< energy landing beyond its radius
    };

    inline HalationKernel halationKernel( const Tube& tube, double texelMmX, double texelMmY, int radius )
    {
        HalationKernel kernel;
        kernel.m_radius          = radius;
        const int           size = 2 * radius + 1;
        std::vector<double> grid( size_t( size ) * size, 0.0 );

        const double  t           = tube.m_thicknessMm;
        const double  absorption  = -std::log( double( tube.m_transmission ) ) / t; // per mm
        constexpr int kThetaSteps = 3000;
        constexpr int kPhiSteps   = 720;
        const double  dTheta      = 0.5 * kPi / kThetaSteps;
        for ( int i = 0; i < kThetaSteps; ++i )
        {
            const double theta = ( i + 0.5 ) * dTheta;
            // Lambertian emission puts sin(2 theta) d theta of its power at this angle.
            const double power = std::sin( 2.0 * theta ) * dTheta * glassToAirReflectance( theta, tube.m_index ) *
                                 std::exp( -absorption * 2.0 * t / std::cos( theta ) ) * tube.m_phosphorAlbedo;
            const double r     = 2.0 * t * std::tan( theta );
            for ( int k = 0; k < kPhiSteps; ++k )
            {
                const double phi = ( k + 0.5 ) * 2.0 * kPi / kPhiSteps;
                // Bilinear deposit keeps the kernel smooth.
                const double x     = r * std::cos( phi ) / texelMmX;
                const double y     = r * std::sin( phi ) / texelMmY;
                const double share = power / kPhiSteps;
                if ( std::abs( x ) >= radius || std::abs( y ) >= radius )
                {
                    kernel.m_truncated += share;
                    continue;
                }
                const int    x0  = int( std::floor( x ) );
                const int    y0  = int( std::floor( y ) );
                const double fx  = x - x0;
                const double fy  = y - y0;
                const std::function<void( int, int, double )> add = [&]( int dx, int dy, double w )
                { grid[size_t( dy + radius ) * size + size_t( dx + radius )] += share * w; };
                add( x0, y0, ( 1 - fx ) * ( 1 - fy ) );
                add( x0 + 1, y0, fx * ( 1 - fy ) );
                add( x0, y0 + 1, ( 1 - fx ) * fy );
                add( x0 + 1, y0 + 1, fx * fy );
                kernel.m_total += share;
            }
        }

        kernel.m_value.resize( size_t( radius + 1 ) * ( radius + 1 ) );
        for ( int y = 0; y <= radius; ++y )
        {
            for ( int x = 0; x <= radius; ++x )
            {
                const std::function<double( int, int )> at       = [&]( int dx, int dy ) { return grid[size_t( dy + radius ) * size + size_t( dx + radius )]; };
                kernel.m_value[size_t( y ) * ( radius + 1 ) + x] = float( 0.25 * ( at( x, y ) + at( -x, y ) + at( x, -y ) + at( -x, -y ) ) );
            }
        }
        return kernel;
    }

    //! Where the ray from the eye through (x, 0) or (0, y) on the plane touching the front of the
    //! glass lands on the phosphor. The same construction as phosphorPoint() in the shader.
    inline double phosphorOffset( const Tube& tube, double planeOffset, bool flat = false )
    {
        const double radius = tube.m_faceRadiusMm;
        const double eye    = tube.m_viewingDistanceMm;
        // 2D: z toward the viewer, sphere centre at (0, -radius).
        double       dx     = planeOffset;
        double       dz     = -eye;
        const double length = std::hypot( dx, dz );
        dx /= length;
        dz /= length;

        if ( flat )
        {
            // Straight through a slab: the angle inside follows Snell's law.
            const double inside = dx / tube.m_index;
            return planeOffset + tube.m_thicknessMm * inside / std::sqrt( 1.0 - inside * inside );
        }

        const double ocz = eye + radius;
        const double b   = ocz * dz;
        const double hit = -b - std::sqrt( std::max( 0.0, b * b - ( ocz * ocz - radius * radius ) ) );
        const double px  = dx * hit;
        const double pz  = eye + dz * hit;

        // Snell's law at the front surface.
        const double nx    = px / radius;
        const double nz    = ( pz + radius ) / radius;
        const double eta   = 1.0 / tube.m_index;
        const double cosIn = -( nx * dx + nz * dz );
        const double k     = 1.0 - eta * eta * ( 1.0 - cosIn * cosIn );
        const double tx    = eta * dx + ( eta * cosIn - std::sqrt( k ) ) * nx;
        const double tz    = eta * dz + ( eta * cosIn - std::sqrt( k ) ) * nz;

        const double inner   = radius - tube.m_thicknessMm;
        const double qz      = pz + radius;
        const double bi      = px * tx + qz * tz;
        const double through = -bi - std::sqrt( std::max( 0.0, bi * bi - ( px * px + qz * qz - inner * inner ) ) );
        return px + tx * through;
    }

    //! The offset on the front plane at which the picture edge (halfMm on the phosphor) appears.
    inline double apparentHalfSize( const Tube& tube, double halfMm, bool flat = false )
    {
        double lo = 0.0;
        double hi = 2.0 * halfMm;
        for ( int i = 0; i < 60; ++i )
        {
            const double mid                                         = 0.5 * ( lo + hi );
            ( phosphorOffset( tube, mid, flat ) < halfMm ? lo : hi ) = mid;
        }
        return 0.5 * ( lo + hi );
    }

    //! How far the black around the picture reaches beyond it as it fades out, in mm on the face of the
    //! set. The output's shader and the window's shadow share it, so that the two meet without a seam.
    inline float shadowWidthMm( const Tube& tube )
    {
        return tube.m_heightMm / 14;
    }

} // namespace crt

#endif // CRTME_CORE_GLASS_H
