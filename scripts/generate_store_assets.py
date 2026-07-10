#!/usr/bin/env python3
"""Generate RePebble icons and marketing banner from canonical web assets."""

from pathlib import Path
from urllib.request import Request, urlopen
from io import BytesIO

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "store-assets"
LOGO_URL = "https://caltrain.app/mobile_logo192.png"
GABBRO_FRAME_URL = (
    "https://apps.repebble.com/images/screenshot_slider_background_gabbro.png"
)


def fetch_png(url: str) -> Image.Image:
    request = Request(url, headers={"User-Agent": "Mozilla/5.0 store-asset-builder"})
    with urlopen(request) as response:
        return Image.open(BytesIO(response.read())).convert("RGBA")


def rounded_image(image: Image.Image, size: int, radius: int) -> Image.Image:
    resized = image.resize((size, size), Image.Resampling.LANCZOS)
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    resized.putalpha(mask)
    return resized


def framed_watch(frame: Image.Image, screenshot_path: Path, height: int) -> Image.Image:
    screenshot = Image.open(screenshot_path).convert("RGBA")
    ratio = height / frame.height
    width = round(frame.width * ratio)
    composed = frame.resize((width, height), Image.Resampling.LANCZOS)

    # Resize the native screenshot exactly once into the final-size inner
    # bezel. Avoiding an enlarge-then-shrink pass keeps Pebble typography even.
    screen_size = round(340 * ratio)
    screenshot = screenshot.resize(
        (screen_size, screen_size), Image.Resampling.LANCZOS
    )
    composed.alpha_composite(
        screenshot, (round(81 * ratio), round(180 * ratio))
    )
    return composed


def font(size: int, rounded: bool = False) -> ImageFont.FreeTypeFont:
    name = "SFNSRounded.ttf" if rounded else "SFNS.ttf"
    return ImageFont.truetype(f"/System/Library/Fonts/{name}", size=size)


def create_banner(logo: Image.Image, frame: Image.Image) -> Image.Image:
    width, height = 720, 320
    scale = 4
    banner_art = Image.new("RGBA", (width * scale, height * scale), "#e72e3d")
    draw = ImageDraw.Draw(banner_art)

    def box(values: tuple[int, ...]) -> tuple[int, ...]:
        return tuple(value * scale for value in values)

    # A dark platform-shaped base and a quiet route line add depth without
    # competing with the app screenshots.
    draw.polygon(
        [(0, 274 * scale), (430 * scale, 232 * scale),
         (720 * scale, 250 * scale), (720 * scale, 320 * scale), (0, 320 * scale)],
        fill="#171717",
    )
    draw.line(
        [(34 * scale, 253 * scale), (345 * scale, 222 * scale)],
        fill="#ffffff",
        width=2 * scale,
    )
    for x, y in ((48, 252), (145, 242), (246, 232), (340, 223)):
        draw.ellipse(box((x - 4, y - 4, x + 4, y + 4)), fill="white")

    icon = rounded_image(logo, 70 * scale, 15 * scale)
    banner_art.alpha_composite(icon, (36 * scale, 28 * scale))

    draw.text(
        (122 * scale, 29 * scale), "Caltrain.app",
        font=font(35 * scale, rounded=True), fill="white", stroke_width=scale,
    )
    pill_font = font(12 * scale)
    pill_text = "For Pebble"
    pill_bounds = draw.textbbox((0, 0), pill_text, font=pill_font)
    pill_left = 123 * scale
    pill_padding = 11 * scale
    pill_right = pill_left + (pill_bounds[2] - pill_bounds[0]) + 2 * pill_padding
    draw.rounded_rectangle(
        (pill_left, 72 * scale, pill_right, 95 * scale),
        radius=11 * scale,
        fill="#171717",
    )
    draw.text(
        (pill_left + pill_padding - pill_bounds[0], 75 * scale),
        pill_text,
        font=pill_font,
        fill="white",
    )

    draw.text(
        (36 * scale, 124 * scale), "Live departures.",
        font=font(27 * scale, rounded=True), fill="white",
    )
    draw.text(
        (36 * scale, 157 * scale), "Offline schedules.",
        font=font(27 * scale, rounded=True), fill="white",
    )
    draw.text(
        (37 * scale, 202 * scale), "Round 2  +  Time 2",
        font=font(15 * scale), fill="#171717",
    )

    banner = banner_art.resize((width, height), Image.Resampling.LANCZOS)

    departures = framed_watch(
        frame, ROOT / "screenshots/store/round2/01-departures.png", 320
    )
    timeline = framed_watch(
        frame, ROOT / "screenshots/store/round2/04-timeline.png", 302
    )

    # The secondary watch sits behind and is intentionally cropped by the
    # banner edge, keeping the primary departure screen dominant.
    banner.alpha_composite(timeline, (548, 9))
    banner.alpha_composite(departures, (390, 0))
    return banner


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    logo = fetch_png(LOGO_URL)
    frame = fetch_png(GABBRO_FRAME_URL)

    logo.resize((144, 144), Image.Resampling.LANCZOS).save(OUTPUT / "icon-large.png")
    logo.resize((48, 48), Image.Resampling.LANCZOS).save(OUTPUT / "icon-small.png")
    create_banner(logo, frame).convert("RGB").save(
        OUTPUT / "marketing-banner.png", optimize=True
    )


if __name__ == "__main__":
    main()
