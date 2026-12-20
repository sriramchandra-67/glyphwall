#!/usr/bin/env python3
"""Rebuild the three original Glyphfall scenes with Pillow and FFmpeg."""
import argparse
from math import cos, sin, tau
from pathlib import Path
from random import Random
import subprocess

from PIL import Image, ImageColor, ImageDraw


def gradient(size, stops):
    column = Image.new('RGB', (1, size[1]))
    for (a, c), (b, d) in zip(stops, stops[1:]):
        rgb = zip(ImageColor.getrgb(c), ImageColor.getrgb(d))
        ramp = [(v, w-v) for v, w in rgb]
        for y in range(a, b):
            column.putpixel((0, y), tuple(round(v + delta*(y-a)/(b-a)) for v, delta in ramp))
    return column.resize(size)


def circle(draw, x, y, radius, color):
    draw.ellipse((x-radius, y-radius, x+radius, y+radius), color)


def glow(img, x, y, radius, color, strength=255):
    mask = Image.radial_gradient('L').resize((radius*2, radius*2))
    mask = mask.point(lambda v: strength*max(0, 1-v/178)**2)
    img.paste(color, (int(x)-radius, int(y)-radius, int(x)+radius, int(y)+radius), mask)


def landscape():
    rng = Random(281)
    im = gradient((1920, 1080), [(0, '#051031'), (280, '#1255a9'), (520, '#58b6e7'),
                                 (715, '#ffb360'), (716, '#2477ae'), (1080, '#030b28')])
    glow(im, 549, 434, 645, '#ff801b')
    draw = ImageDraw.Draw(im)
    for _ in range(380):
        x, y = rng.randrange(1920), rng.randrange(380)
        circle(draw, x, y, rng.choice([1, 1, 1, 2]), '#99dffa')
    for r in [239, 250, 410]:
        draw.arc((549-r, 434-r, 549+r, 434+r), 172, 338, '#ffd697', 2)
    circle(draw, 549, 434, 178, '#ffae35')
    circle(draw, 549, 426, 169, '#ffdb73')
    for i in range(48):
        x, y = rng.randint(0, 1000), rng.randint(380, 560)
        draw.line((x, y, x+rng.randint(30, 200), y), '#ffa85c', rng.randint(1, 5))

    def ridge(a, b, amount):
        x, y = a
        u, v = b
        if u-x < 7:
            return [a]
        middle = (int((x+u)/2), (y+v)/2+rng.uniform(-amount, amount))
        return ridge(a, middle, amount*.57) + ridge(middle, b, amount*.57)

    # Jagged mountain ridges, warm western faces and glacial blue eastern shade.
    for corners, shade, highlight in [
        ([(0, 344), (180, 460), (277, 421), (533, 583), (837, 341), (924, 410),
          (1102, 203), (1250, 351), (1322, 326), (1500, 452), (1920, 266)],
         '#1c64a4', '#9ee3fa'),
        ([(0, 433), (228, 568), (293, 533), (554, 664), (821, 514), (872, 538),
          (1120, 404), (1222, 494), (1400, 441), (1700, 516), (1920, 375)],
         '#103672', '#338cbe'),
        ([(0, 535), (481, 692), (647, 675), (944, 598), (1048, 604), (1450, 494), (1920, 572)],
         '#081c42', '#164271')]:
        for a, b in zip(corners, corners[1:]):
            chain = ridge(a, b, (b[0]-a[0])*.12) + [b]
            draw.polygon(chain + [(b[0], 718), (a[0], 718)], shade)
            for (x, y), (u, v) in zip(chain, chain[1:]):
                if y > v:
                    depth = rng.randint(15, 116)
                    draw.polygon([(x, y), (u, v), (x-depth*.37, y+depth)], highlight)
                draw.line((x, y, u, v), '#ffc77f' if x < 1140 else highlight, 3)

    # Water, sunset and beacon reflections.
    for _ in range(2900):
        y = rng.randrange(718, 1080)
        x = rng.randrange(1920)
        color = rng.choice(['#2276bb', '#389dde', '#15478b', '#0c326f'])
        draw.line((x, y, x+rng.randrange(5, 87), y), color, rng.choice([1, 1, 2]))
    for center, spread in [(549, 210), (1444, 78)]:
        for _ in range(450):
            y = rng.randrange(718, 1075)
            x = rng.gauss(center, spread*(y-510)/880)
            length = rng.random()*spread*(1210-y)/650
            draw.line((x-length, y, x+length, y), rng.choice(['#ffd875', '#ff8a26', '#ffb222']),
                      rng.randrange(1, 6))

    # A tall, striped lighthouse isolated against the sky.
    x = 1444
    glow(im, x, 238, 300, '#ff932b', 190)
    draw.polygon([(x, 241), (764, 298), (922, 246)], '#ffce72')
    draw.polygon([(x-37, 296), (x-82, 643), (x+82, 643), (x+37, 296)], '#ffd385')
    draw.polygon([(x+14, 300), (x+28, 643), (x+82, 643), (x+37, 296)], '#0b1f4d')
    for y in [330, 458, 586]:
        width = 42 + (y-330)//8
        draw.polygon([(x-width, y), (x+width, y), (x+width+7, y+61), (x-width-7, y+61)], '#bb3622')
        draw.rectangle((x-12, y+18, x+8, y+46), '#100e24')
    draw.rectangle((x-67, 278, x+67, 303), '#090f24')
    draw.rectangle((x-50, 204, x+50, 278), '#0e1a37')
    draw.rectangle((x-41, 212, x+41, 270), '#ffae28')
    circle(draw, x, 241, 29, '#fff8be')
    draw.polygon([(x-66, 206), (x+66, 206), (x, 145)], '#091633')
    draw.line((x, 117, x, 176), '#101526', 6)
    circle(draw, x, 114, 7, '#ffda76')
    for edge in [[(877, 751), (1210, 681), (1406, 599), (1533, 610), (1900, 475), (1920, 475)],
                 [(0, 566), (198, 628), (384, 742)]]:
        land = []
        for a, b in zip(edge, edge[1:]):
            land.extend(ridge(a, b, 32))
        draw.polygon(land + [edge[-1], (edge[-1][0], 765), (edge[0][0], 765)], '#040b1a')
        for x, y in land:
            if x < 1280 or x > 1540:
                h = rng.uniform(15, 60+max(0, abs(910-x)-625)*.5)
                for j in range(3):
                    yy = y - h + j*h*.27
                    w = h*(.08+j*.035)
                    draw.polygon([(x, yy), (x-w, yy+.5*h), (x+w, yy+.5*h)], '#040b1a')
        for x, y in rng.choices(land, k=60):
            circle(draw, x, y+10, rng.randint(1, 4), '#ff9d35')
    for i in range(9):
        x, y = rng.randint(332, 704), rng.randint(266, 420)
        draw.line((x-18, y-7, x, y, x+11, y-11), '#241525', 4)
    return im


def spline(first, *points):
    result = [first]
    for i in range(0, len(points), 3):
        a, b, c, d = result[-1], *points[i:i+3]
        for j in range(1, 65):
            t = j/64
            s = 1-t
            result.append(tuple(s**3*v + 3*s*s*t*w + 3*s*t*t*x + t**3*y
                                for v, w, x, y in zip(a, b, c, d)))
    return result


def scarlet():
    # A paper-cut fighting fish with a divided tail and comb-like fins.
    black, wine, ruby, red, coral, gold = ('#030409', '#9f071c', '#e60a21',
                                           '#ff2428', '#ff6041', '#ffd693')
    im = Image.new('RGB', (1920, 1080), black)
    d = ImageDraw.Draw(im)

    def shape(color, *points):
        d.polygon(spline(*points), color)

    def fin(first, last, colors, count):
        # Interpolate ribs between two cubic splines, leaving slits near the tips.
        def rib(t):
            return spline(*[(x+t*(u-x), y+t*(v-y)) for (x, y), (u, v) in zip(first, last)])
        for j in range(count):
            a = rib(j/count)
            b = rib((j+1)/count)
            d.polygon(a + b[::-1], colors[j % len(colors)])
            tip = 30 - j%4 * 4
            if j:
                d.polygon(a[tip:] + rib((j+(.19 if j%3 else .4))/count)[:tip-1:-1], black)
            d.line(a[14:tip], coral, 2)

    fin([(859, 643), (553, 705), (681, 121), (153, 207)],
        [(808, 708), (375, 519), (587, 614), (84, 588)], [red, ruby, red, coral], 12)
    fin([(852, 630), (504, 681), (460, 701), (138, 672)],
        [(846, 678), (477, 706), (561, 972), (296, 1019)], [red, ruby, wine, ruby], 10)
    fin([(1330, 253), (916, 122), (849, 185), (634, 47)],
        [(923, 526), (848, 335), (703, 367), (556, 189)], [ruby, red, red, coral], 8)
    fin([(820, 627), (787, 772), (644, 862), (494, 949)],
        [(1326, 572), (1151, 872), (879, 774), (812, 1043)], [wine, ruby, red, ruby], 13)

    shape(ruby, (658, 672), (966, 565), (981, 116), (1481, 231),
          (1570, 245), (1610, 301), (1659, 326), (1614, 353), (1599, 391), (1634, 399),
          (1564, 557), (1231, 742), (951, 712), (822, 692), (783, 644), (658, 672))
    shape(red, (678, 660), (989, 511), (994, 139), (1481, 231),
          (1557, 245), (1603, 286), (1659, 326), (1427, 334), (1242, 586), (678, 660))
    shape(coral, (851, 543), (973, 426), (1141, 111), (1494, 236),
          (1250, 183), (1078, 377), (851, 543))
    shape(wine, (734, 642), (1014, 754), (1391, 529), (1593, 447),
          (1340, 707), (997, 789), (734, 642))
    for j in range(9):
        for k in range(7):
            x = 870 + 53*j + 22*(k%2)
            y = 280 + 56*k + (j-8)**2*4.5
            if y < 646 - 8*max(0, j-3):
                if x < 932 and y < 553: continue
                d.arc((x-35, y-32, x+32, y+33), 111, 230, wine if k%2 else black, 5)
                d.arc((x-29, y-28, x+29, y+28), 132, 212, coral, 3)
    shape(black, (1340, 262), (1239, 410), (1311, 527), (1403, 573),
          (1338, 503), (1317, 432), (1340, 262))
    shape(black, (1541, 395), (1585, 367), (1620, 356), (1685, 314),
          (1650, 368), (1598, 376), (1541, 395))
    shape(coral, (1410, 482), (1477, 480), (1514, 409), (1580, 420),
          (1549, 477), (1473, 519), (1410, 482))
    for radius, color in [(74, black), (58, gold), (41, black)]:
        circle(d, 1456, 332, radius, color)
    circle(d, 1474, 312, 12, '#ffffee')
    shape(black, (1326, 495), (1309, 641), (1171, 795), (984, 886),
          (1079, 716), (1183, 533), (1326, 495))
    fin([(1315, 508), (1165, 547), (1114, 739), (1030, 846)],
        [(1315, 508), (1359, 619), (1276, 763), (1196, 932)], [red, ruby, coral], 7)
    for y in (563, 592, 623):
        d.line(spline((1418, 545), (1402, y+245), (1602, y+133), (1790, y+218)), ruby, 7)
    for x, y, r in [(1712, 273, 13), (1764, 199, 29), (1708, 97, 21), (1816, 126, 7)]:
        circle(d, x, y, r, coral)
        circle(d, x, y+2, r*.74, black)
    return im


def motion_frames():
    rng = Random(311)
    sky = gradient((960, 540), [(0, '#090525'), (225, '#28206c'), (377, '#0c888f'),
                                (540, '#040d37')])
    d = ImageDraw.Draw(sky)
    for _ in range(160):
        circle(d, rng.randint(0, 960), rng.randint(0, 290), rng.choice([0.7, 1, 1.3]), '#96dafa')
    for i in range(-1, 6):
        d.line((i*292, 0, i*292-315, 350), '#5c86cc', 1)

    def ring(x, y, start, end, color, width):
        def point(t):
            return x + 128*cos(t), y + 19*sin(t) - 45*cos(t)
        d.line([point(start+(end-start)*j/80) for j in range(81)], color, width)

    # The orbit, woven landscape and light all close at t = 2pi.
    for frame in range(90):
        t = tau*frame/90
        im = sky.copy()
        d = ImageDraw.Draw(im)
        x = 480 + 260*sin(t)
        y = 201 - 68*cos(t)
        glow(im, x, y, 210, '#ff7e23', 225)
        ring(x, y, tau/2, tau, '#ffade8', 4)
        circle(d, x, y, 87, '#f73449')
        circle(d, x-6, y-7, 79, '#ff8624')
        circle(d, x-14, y-14, 68, '#ffcb36')
        circle(d, x-26, y-20, 52, '#fff7a5')
        ring(x, y, 0, tau/2, '#b0125a', 12)
        ring(x, y, 0, tau/2, '#ffd2ed', 5)
        circle(d, x+106*cos(t), y+17*sin(t)-39*cos(t), 9, '#ffffff')
        last = None
        for j in range(53):
            row = [(k*13 + j*3, 341 + j*4 + 48*sin(k*.136 + t + j*.083)
                    + 19*cos(j*.127 - t + k*.25)) for k in range(-13, 76)]
            if last:
                d.polygon(last + row[::-1], '#051836')
                for a, b in zip(last, row):
                    d.line((a, b), '#2bb3bf', 1)
            d.line(row, '#69faed' if j % 5 == 0 else '#22729a', 1)
            last = row
        yield im


def write_videos(folder):
    cmd = ['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', '-f', 'rawvideo',
           '-pixel_format', 'rgb24', '-s', '960x540', '-r', '30', '-i', '-',
           '-vf', 'scale=out_color_matrix=bt709,format=yuv420p', '-colorspace', 'bt709',
           '-c:v', 'libx264', '-threads', '3', '-crf', '15', '-preset', 'veryfast',
           folder / 'motion.mp4',
           '-vf', 'scale=out_color_matrix=bt709,format=yuv420p', '-colorspace', 'bt709',
           '-c:v', 'libvpx-vp9', '-threads', '3', '-row-mt', '1', '-b:v', '0',
           '-crf', '19', '-deadline', 'realtime', '-cpu-used', '5', folder / 'motion.webm']
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as ffmpeg:
        for frame in motion_frames():
            ffmpeg.stdin.write(frame.tobytes())
        ffmpeg.stdin.close()
        if ffmpeg.wait():
            raise subprocess.CalledProcessError(ffmpeg.returncode, cmd)
    subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', '-i', folder / 'motion.mp4',
                    '-c', 'copy', folder / 'motion.mkv'], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--stills-only', action='store_true')
    args = parser.parse_args()
    args.directory.mkdir(exist_ok=True, parents=True)
    landscape().save(args.directory / 'landscape.png')
    scarlet().save(args.directory / 'scarlet.png')
    if not args.stills_only:
        write_videos(args.directory)
