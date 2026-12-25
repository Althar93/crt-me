"""The faceplate: light trapped and scattered within it, and the path to the viewer's eye.

Coordinates are millimetres with the middle of the front surface at the origin, x right,
y down and z towards the viewer. The room is dark.
"""
import numpy as np


def reflectance(theta, index):
    """Share of unpolarised light reflected going from glass into air (Fresnel)."""
    sine_out = index * np.sin(theta)
    cos_in = np.cos(theta)
    cos_out = np.sqrt(np.clip(1.0 - sine_out**2, 0.0, 1.0))
    s = (index * cos_in - cos_out) / (index * cos_in + cos_out)
    p = (index * cos_out - cos_in) / (index * cos_out + cos_in)
    return np.where(sine_out >= 1.0, 1.0, 0.5 * (s * s + p * p))


def bounce_kernel(tube, texel_mm):
    """Where light lands after one trip: phosphor, front surface, phosphor, scattered again.

    A share of the light that left the phosphor, on a grid of texel_mm, centred. The plate is
    taken as flat over the distance travelled.
    """
    t = tube.thickness_mm
    absorption = -np.log(tube.transmission) / t
    steps = 4000
    theta = (np.arange(steps) + 0.5) * 0.5 * np.pi / steps
    # A matt (Lambertian) screen puts sin(2 theta) d theta of its light at each angle.
    power = (np.sin(2 * theta) * (0.5 * np.pi / steps) * reflectance(theta, tube.index)
             * np.exp(-absorption * 2 * t / np.cos(theta)) * tube.reflectance)
    distance = 2 * t * np.tan(theta)
    # Tint leaves next to nothing of the light beyond this.
    reach = int(np.ceil(12 * t / texel_mm))
    kernel = np.zeros((2 * reach + 1, 2 * reach + 1))
    turns = 720
    for phi in (np.arange(turns) + 0.5) * 2 * np.pi / turns:
        x = distance * np.cos(phi) / texel_mm + reach
        y = distance * np.sin(phi) / texel_mm + reach
        inside = (x >= 0) & (x < 2 * reach) & (y >= 0) & (y < 2 * reach)
        x0, y0 = x[inside].astype(int), y[inside].astype(int)
        fx, fy = x[inside] - x0, y[inside] - y0
        share = power[inside] / turns
        for dy, dx, weight in ((0, 0, (1 - fx) * (1 - fy)), (0, 1, fx * (1 - fy)),
                               (1, 0, (1 - fx) * fy), (1, 1, fx * fy)):
            np.add.at(kernel, (y0 + dy, x0 + dx), share * weight)
    return kernel


def halation(light, tube, sample_mm, texel_mm=0.5):
    """The extra light the screen gives after any number of trips through the glass.

    light is (3, rows, columns). Each trip convolves with the same kernel, so all of them
    together are K / (1 - K) in the frequency domain.
    """
    block = max(int(round(texel_mm / sample_mm)), 1)
    colours, rows, columns = light.shape
    small_rows, small_columns = -(-rows // block), -(-columns // block)
    padded = np.zeros((colours, small_rows * block, small_columns * block))
    padded[:, :rows, :columns] = light
    small = padded.reshape(colours, small_rows, block, small_columns, block).mean(axis=(2, 4))

    kernel = bounce_kernel(tube, block * tube.width_mm / columns)
    reach = kernel.shape[0] // 2
    size = (small_rows + 2 * reach, small_columns + 2 * reach)
    placed = np.zeros(size)
    placed[:kernel.shape[0], :kernel.shape[1]] = kernel
    placed = np.roll(placed, (-reach, -reach), axis=(0, 1))
    response = np.fft.rfft2(placed)
    spread = np.fft.irfft2(np.fft.rfft2(small, s=size) * response / (1 - response), s=size)
    spread = np.maximum(spread[:, :small_rows, :small_columns], 0.0)

    # Back to the fine grid; the glow is smooth.
    y = (np.arange(rows) + 0.5) / block - 0.5
    x = (np.arange(columns) + 0.5) / block - 0.5
    return np.array([bilinear(channel, y[:, None], x[None, :]) for channel in spread])


def bilinear(image, y, x):
    """Reads image between its cells; coordinates beyond the edges take the edge."""
    y = np.clip(y, 0, image.shape[0] - 1)
    x = np.clip(x, 0, image.shape[1] - 1)
    y0 = np.minimum(y.astype(int), image.shape[0] - 2)
    x0 = np.minimum(x.astype(int), image.shape[1] - 2)
    fy, fx = y - y0, x - x0
    top = image[y0, x0] * (1 - fx) + image[y0, x0 + 1] * fx
    bottom = image[y0 + 1, x0] * (1 - fx) + image[y0 + 1, x0 + 1] * fx
    return top * (1 - fy) + bottom * fy


def surface_hit(tube, origin, ray, radius):
    """Distance along each ray to a surface of the faceplate of the given outer radius."""
    centre = np.array([0.0, 0.0, -tube.radius_mm])
    from_centre = origin - centre
    if tube.faceplate == "flat":
        return (radius - from_centre[..., 2]) / ray[..., 2]
    axes = [0, 2] if tube.faceplate == "cylindrical" else [0, 1, 2]
    a = np.sum(ray[..., axes] ** 2, axis=-1)
    b = np.sum(from_centre[..., axes] * ray[..., axes], axis=-1)
    c = np.sum(from_centre[..., axes] ** 2, axis=-1) - radius**2
    return (-b - np.sqrt(np.maximum(b * b - a * c, 0.0))) / a


def trace(tube, plane_x, plane_y):
    """Follows rays from the eye through points on the front plane to the phosphor.

    Returns where each lands (x, y in mm) and how much of the light there gets through.
    """
    eye = np.array([0.0, 0.0, tube.viewing_mm])
    target = np.stack(np.broadcast_arrays(plane_x, plane_y, 0.0), axis=-1)
    ray = target - eye
    ray /= np.linalg.norm(ray, axis=-1, keepdims=True)
    front = eye + ray * surface_hit(tube, eye, ray, tube.radius_mm)[..., None]

    normal = front - np.array([0.0, 0.0, -tube.radius_mm])
    if tube.faceplate == "cylindrical":
        normal[..., 1] = 0.0
    if tube.faceplate == "flat":
        normal[..., 0] = normal[..., 1] = 0.0
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)

    # Snell's law.
    ratio = 1.0 / tube.index
    cos_air = -np.sum(ray * normal, axis=-1, keepdims=True)
    cos_glass = np.sqrt(1.0 - ratio**2 * (1.0 - cos_air**2))
    inside = ratio * ray + (ratio * cos_air - cos_glass) * normal
    length = surface_hit(tube, front, inside, tube.radius_mm - tube.thickness_mm)
    back = front + inside * length[..., None]

    theta = np.arccos(np.clip(cos_glass[..., 0], -1.0, 1.0))
    through = (1.0 - reflectance(theta, tube.index)) * tube.transmission ** (length / tube.thickness_mm)
    return back[..., 0], back[..., 1], through


def apparent_half_size(tube, half_mm, axis):
    """How far from the middle of the front plane the picture's edge appears."""
    low, high = 0.0, 2.0 * half_mm
    for _ in range(50):
        middle = 0.5 * (low + high)
        point = [0.0, 0.0]
        point[axis] = middle
        landed = trace(tube, *point)[axis]
        low, high = (middle, high) if landed < half_mm else (low, middle)
    return 0.5 * (low + high)


def shrunk(image, factor):
    """One value per factor x factor block, weighted by a Gaussian half a new pixel wide, so
    that detail too fine for the output fades instead of making moire.
    """
    sigma = 0.5 * factor
    centre = (factor - 1) / 2
    offsets = np.arange(int(np.floor(centre - 3 * sigma)), int(np.ceil(centre + 3 * sigma)) + 1)
    weights = np.exp(-0.5 * ((offsets - centre) / sigma) ** 2)
    weights /= weights.sum()
    for axis in (0, 1):
        count = image.shape[axis] // factor
        image = sum(w * np.take(image, np.clip(np.arange(count) * factor + o, 0, image.shape[axis] - 1), axis)
                    for o, w in zip(offsets, weights))
    return image


def view(light, tube, width, height, super_samples=3, window=None):
    """The picture as the eye receives it: (3, height, width), for a viewer head on.

    The frame is filled by the picture's edges at their middles, as CRT-me fills its window.
    White at the middle of the screen keeps the level it had at the phosphor. window is
    (left, top, width, height) in output pixels, to draw only that part of the frame.
    """
    colours, rows, columns = light.shape
    half_x = apparent_half_size(tube, tube.width_mm / 2, 0)
    half_y = apparent_half_size(tube, tube.height_mm / 2, 1)
    left, top, part_width, part_height = window or (0, 0, width, height)
    across = left * super_samples + np.arange(part_width * super_samples) + 0.5
    down = top * super_samples + np.arange(part_height * super_samples) + 0.5
    plane_x = (across / (width * super_samples) - 0.5) * 2 * half_x
    plane_y = (down / (height * super_samples) - 0.5) * 2 * half_y
    x, y, through = trace(tube, plane_x[None, :], plane_y[:, None])
    u = x / tube.width_mm + 0.5
    v = y / tube.height_mm + 0.5
    on_screen = (u >= 0) & (u <= 1) & (v >= 0) & (v <= 1)
    gain = through / trace(tube, 0.0, 0.0)[2] * on_screen
    return np.array([shrunk(bilinear(channel, v * rows - 0.5, u * columns - 0.5) * gain, super_samples)
                     for channel in light])
