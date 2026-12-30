#!/usr/bin/env python3
"""Regenerate the Android, iOS and tvOS icons and banners from Billy Frontier's own art.

Sources (both shipped with the game):
  packaging/io.jor.billyfrontier.png  128x128 round portrait, the desktop icon. Used for the
                                       small Android launcher icons, where it reads best.
  Data/Images/Logo.png                1024x768 title screen. Used for every large image:
                                       the iOS App Store icon, tvOS layered icons and top
                                       shelf, and the Android TV banner.

Usage: python3 tools/generate_platform_icons.py   (requires Pillow)
"""

import os

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PORTRAIT = os.path.join(ROOT, "packaging", "io.jor.billyfrontier.png")
TITLE = os.path.join(ROOT, "Data", "Images", "Logo.png")

ANDROID_RES = os.path.join(ROOT, "AndroidBuild", "app", "src", "main", "res")
IOS_ICON = os.path.join(ROOT, "iOSBuild", "BillyFrontier", "Assets.xcassets", "AppIcon.appiconset", "Icon-1024.png")
TV_BRAND = os.path.join(ROOT, "tvOSBuild", "BillyFrontier", "Assets.xcassets", "App Icon & Top Shelf Image.brandassets")

# Center of the "Billy Frontier" logotype on the 1024x768 title screen
LOGO_CX = 512
LOGO_CY = 300


def title():
    return Image.open(TITLE).convert("RGB")


def crop_centered(img, cx, cy, w, h):
    """Crop a w x h box centered on (cx, cy), shifted to stay inside the image."""
    x0 = int(round(min(max(cx - w / 2, 0), img.width - w)))
    y0 = int(round(min(max(cy - h / 2, 0), img.height - h)))
    return img.crop((x0, y0, x0 + w, y0 + h))


def save(img, path, **kw):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, **kw)
    print("wrote", os.path.relpath(path, ROOT), img.size)


def android_icons():
    portrait = Image.open(PORTRAIT).convert("RGBA")
    for density, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        save(portrait.resize((size, size), Image.LANCZOS),
             os.path.join(ANDROID_RES, "mipmap-%s" % density, "ic_launcher.png"), optimize=True)
    for density, size in (("mdpi", 80), ("hdpi", 120), ("xhdpi", 160), ("xxhdpi", 240), ("xxxhdpi", 320)):
        save(portrait.resize((size, size), Image.LANCZOS),
             os.path.join(ANDROID_RES, "mipmap-television-%s" % density, "ic_launcher.png"), optimize=True)


def android_banners():
    # Android TV banner: 16:9 with the game's name. 1024x576 window centered on the logotype.
    banner = crop_centered(title(), LOGO_CX, LOGO_CY + 40, 1024, 576)
    for folder, size in (("drawable", (320, 180)), ("drawable-mdpi", (160, 90)), ("drawable-hdpi", (240, 135)),
                         ("drawable-xhdpi", (320, 180)), ("drawable-xxhdpi", (480, 270)),
                         ("drawable-xxxhdpi", (640, 360))):
        save(banner.resize(size, Image.LANCZOS), os.path.join(ANDROID_RES, folder, "banner.jpg"),
             quality=92, optimize=True)


def ios_icon():
    # The App Store icon must be opaque: no alpha channel.
    square = crop_centered(title(), LOGO_CX, 384, 712, 712)		# inside the picture's border
    save(square.resize((1024, 1024), Image.LANCZOS), IOS_ICON, optimize=True)


def tvos_icons():
    # Layered icon back layer, 5:3. Full-bleed: tvOS adds its own corner rounding and parallax.
    back = crop_centered(title(), LOGO_CX, LOGO_CY + 40, 1024, 614)
    save(back.resize((400, 240), Image.LANCZOS),
         os.path.join(TV_BRAND, "App Icon.imagestack", "Back.imagestacklayer", "Content.imageset", "Icon-400x240.png"),
         optimize=True)
    save(back.resize((1280, 768), Image.LANCZOS),
         os.path.join(TV_BRAND, "App Icon - App Store.imagestack", "Back.imagestacklayer", "Content.imageset",
                      "Icon-1280x768.png"), optimize=True)

    # Top shelf: the title scene at 720 high in the middle, feathered into a blurred,
    # stretched copy of itself so the wide formats don't need a blurry upscale of the logo.
    src = title()
    for w, h, folder, name in ((1920, 720, "Top Shelf Image.imageset", "TopShelf-1920x720.png"),
                               (2320, 720, "Top Shelf Image Wide.imageset", "TopShelf-2320x720.png")):
        bg = src.resize((w, int(src.height * w / src.width)), Image.BICUBIC)
        bg = crop_centered(bg, w / 2, bg.height * (LOGO_CY + 60) / src.height, w, h)
        bg = bg.filter(ImageFilter.GaussianBlur(radius=24))
        bg = Image.eval(bg, lambda v: int(v * 0.62))

        fg_h = h
        fg_w = int(round(src.width * fg_h / src.height))
        band = crop_centered(src, LOGO_CX, LOGO_CY + 60, src.width, int(round(src.height * 0.75)))
        fg = band.resize((int(round(band.width * fg_h / band.height)), fg_h), Image.LANCZOS)
        fg_w = fg.width

        mask = Image.new("L", (fg_w, fg_h), 0)
        feather = int(fg_w * 0.12)
        ImageDraw.Draw(mask).rectangle([feather, 0, fg_w - 1 - feather, fg_h], fill=255)
        mask = mask.filter(ImageFilter.GaussianBlur(radius=feather / 2.5))

        bg.paste(fg, ((w - fg_w) // 2, 0), mask)
        save(bg, os.path.join(TV_BRAND, folder, name), optimize=True)


def main():
    android_icons()
    android_banners()
    ios_icon()
    tvos_icons()


if __name__ == "__main__":
    main()
