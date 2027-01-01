#!/usr/bin/env python3
"""The two diagrams of the documentation of vibebrass.lib, docs/images/vibebrass-{model,library}.svg, in the style of
those of Faust VibeStrings and Faust VibeOrgan."""
import re
from html import escape
from pathlib import Path

DOCS = Path(__file__).resolve().parents[1] / 'docs/images'
STYLE = '''  <style>
    text { fill: #24292f; font-size: 13px }
    .bt { font-size: 16px; font-weight: bold }
    .t { font-size: 14.5px; font-weight: bold }
    .rate { fill: #57606a; font-style: italic }
    .l { fill: #57606a; font-size: 12px }
    .k, .f { font-family: Menlo, Consolas, monospace; font-size: 11.5px }
    .k { fill: #b0440a; font-weight: bold }
    .f { fill: #57606a }
    .b1 { fill: #fdf0e2 } .b2 { fill: #e6eff9 } .b3 { fill: #e9f4e6 } .b4 { fill: #f0ebf7 } .b5 { fill: #f3f1ea }
    .box { fill: #ffffff; stroke: #6e7781; stroke-width: 1.2 }
    .key { stroke: #24292f; stroke-width: 2.2 }
    .s { fill: none; stroke: #24292f; stroke-width: 1.8 }
    .c { fill: none; stroke: #b0440a; stroke-width: 1.6; stroke-dasharray: 5 4 }
  </style>
  <defs>
    <marker id="s" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="9" markerHeight="9" markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0 L10 5 L0 10 z" fill="#24292f"/></marker>
    <marker id="c" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="9" markerHeight="9" markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0 L10 5 L0 10 z" fill="#b0440a"/></marker>
  </defs>'''


class Drawing:
    def __init__(self, height, title, desc):
        self.out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 {height}" font-family="Helvetica, Arial, sans-serif" '
                    'role="img" aria-labelledby="title desc">', f'  <title id="title">{title}</title>', f'  <desc id="desc">{desc}</desc>', STYLE,
                    f'  <rect width="1000" height="{height}" fill="#ffffff"/>']
        self.head, self.bands = len(self.out), []   # the bands are drawn first, under the arrows

    def text(self, x, y, s, cls, anchor='middle'):
        self.out.append(f'  <text x="{x}" y="{y}" class="{cls}" text-anchor="{anchor}">{escape(s)}</text>')

    def band(self, y, h, n, title, rate=''):
        self.bands.append(f'  <rect x="10" y="{y}" width="980" height="{h}" rx="10" class="b{n}"/>')
        self.text(34, y + 24, title, 'bt', 'start')
        self.text(974, y + 24, rate, 'rate', 'end') if rate else None

    def box(self, x, y, w, h, title, *lines, key=False):
        """A line is plain text, k:parameters or f:names of the library."""
        self.out.append(f'  <rect x="{x}" y="{y}" width="{w}" height="{h}" rx="7" class="box{" key" if key else ""}"/>')
        at = y + h / 2 - (len(lines) * 17) / 2 + 5
        self.text(x + w / 2, at, title, 't')
        for i, line in enumerate(lines):
            m = re.match(r'([kf]):(.*)', line)
            self.text(x + w / 2, at + 18 + 17 * i, m[2] if m else line, m[1] if m else 'd')

    def arrow(self, *points, kind='s', head=True):
        d = 'M' + ' L'.join(f'{x} {y}' for x, y in points)
        self.out.append(f'  <path d="{d}" class="{kind}"' + (f' marker-end="url(#{kind})"' if head else '') + '/>')

    def dot(self, x, y, kind='s'):
        self.out.append(f'  <circle cx="{x}" cy="{y}" r="3.2" fill="{"#24292f" if kind == "s" else "#b0440a"}"/>')

    def sign(self, x, y, s):
        self.out.append(f'  <circle cx="{x}" cy="{y}" r="10" class="box"/>')
        self.text(x, y + 5, s, 't')

    def save(self, name):
        (DOCS / name).write_text('\n'.join(self.out[:self.head] + self.bands + self.out[self.head:]) + '\n</svg>\n')


def model():
    d = Drawing(1000, 'The structure of the physical model of vibebrass.lib',
                'The hands choose the breath, the tension of the lips, one of the lengths of the tube and the mute. The lips let a flow into the mouthpipe; '
                'the wave goes on through the tube, where it steepens, to the bell. The bell sends a part of it back, through one of two delays, to the '
                'lips, and lets the rest out. The noises of the valves and of the slide are added. What goes behind the bell is duller. In a hall, a seat gives '
                'the direct sound and the reflections of a musician, and the reverberation is that of the sum of the seats.')
    d.band(10, 144, 1, 'Hands', 'player, or a host · one gesture each 16 samples, straight lines between')
    d.box(34, 46, 210, 94, 'Breath', 'pressure of a note, pp to ff', 'k:ways', 'f:mouth')
    d.box(274, 46, 210, 94, 'Lips', 'their tension, and their buzz', 'k:lip_mass, lip_soft, lip_loud', 'f:frequency, opening, mass')
    d.box(514, 46, 210, 94, 'Valves or slide', 'the next tube, or a glide', 'k:delays, pressed', 'f:routeA, routeB, delayA …')
    d.box(754, 46, 220, 94, 'Mute', 'chosen before a note', 'k:variant, places', 'f:placeA, placeB: a plunger')

    d.band(176, 330, 2, 'The instrument', 'audio rate, 96 kHz · brass')
    d.box(34, 216, 190, 116, 'Lips', 'two masses on a spring;', 'the flow, with the cup,', 'is solved at every sample', 'k:lip_width, compliance', key=True)
    d.box(284, 216, 190, 116, 'Mouthpipe', '78 to 261 cells that', 'scatter two waves', 'k:cells, scatter')
    d.box(534, 216, 190, 116, 'Tube', 'the crests go faster:', 'a loud note is brassy', 'k:segments, steepening')
    d.box(784, 216, 190, 116, 'Bell', '768 to 4096 coefficients for', 'what goes back, 256 to 2048', 'for what goes out', 'k:responses', key=True)
    d.box(409, 392, 440, 90, 'The way home', 'two delays, of the tubes A and B, read between the samples', 'fade: from one to the other, in the time of a valve', 'k:rate, delays')
    d.arrow((172, 140), (172, 216), kind='c')
    d.arrow((379, 140), (379, 192), (202, 192), (202, 216), kind='c')
    d.arrow((619, 140), (619, 192), (752, 192), (752, 392), kind='c')
    d.arrow((804, 140), (804, 216), kind='c')
    d.arrow((224, 246), (284, 246))
    d.text(254, 239, 'flow', 'l')
    d.arrow((284, 296), (224, 296))
    d.text(254, 313, 'echo', 'l')
    d.arrow((474, 246), (534, 246))
    d.arrow((724, 246), (784, 246))
    d.arrow((879, 332), (879, 452), (849, 452))
    d.text(889, 380, 'what goes back', 'l', 'start')
    d.arrow((409, 437), (379, 437), (379, 332))
    d.text(369, 380, 'to the lips', 'l', 'end')
    d.arrow((974, 274), (984, 274), (984, 518), (172, 518), (172, 566))

    d.band(530, 138, 3, 'The sound', 'audio rate · Pa at 1 m')
    d.box(34, 566, 190, 84, 'Brightness', '± 7 dB in the treble', 'f:brightness')
    d.box(284, 566, 190, 84, 'Noises', 'valves that land, a slide', 'f:valveKnock, slideNoise')
    d.sign(554, 608, '+')
    d.box(634, 556, 150, 46, 'Ahead of the bell')
    d.box(634, 614, 150, 46, 'Behind it', 'f:behindBell')
    d.box(824, 566, 150, 84, 'Alone', 'loudness, softEnd', 'f:brass_ui')
    d.arrow((224, 596), (254, 596), (254, 554), (554, 554), (554, 598))
    d.arrow((474, 608), (544, 608))
    d.arrow((564, 608), (598, 608), (598, 579), (634, 579))
    d.arrow((598, 608), (598, 637), (634, 637))
    d.dot(598, 608)
    d.arrow((784, 579), (824, 579))

    d.band(692, 230, 4, 'The hall', 'audio rate · room: 4 halls, 7 arrays of microphones')
    d.box(34, 736, 250, 160, 'A seat', '25 ways to each microphone:', 'the direct sound, a wall, two walls;', 'where the bell points', 'k:sizes, reflections', 'f:seat', key=True)
    d.sign(354, 816, '+')
    d.box(424, 736, 210, 72, 'Walls', '7 classes of reflections, 7 bands', 'k:reflections')
    d.box(424, 824, 210, 72, 'Late field', '336 echoes, 16 lines that turn', 'k:echo_time, field, network')
    d.box(694, 736, 160, 160, 'Diffuse sound', 'both outputs have in', 'common what these', 'microphones have', 'f:reverb', key=True)
    d.box(894, 776, 80, 80, 'Stereo')
    d.arrow((709, 660), (709, 676), (159, 676), (159, 736))
    d.arrow((284, 816), (344, 816))
    d.arrow((354, 880), (354, 826))
    d.text(354, 898, 'the other seats', 'l')
    d.arrow((364, 816), (394, 816), (394, 772), (424, 772))
    d.arrow((394, 816), (394, 860), (424, 860))
    d.dot(394, 816)
    d.arrow((634, 772), (694, 772))
    d.arrow((634, 860), (694, 860))
    d.arrow((854, 816), (894, 816))

    y = 966
    d.text(34, y, 'cells', 'k', 'start')
    d.text(80, y, 'number of the instrument I, or of a hall', 'd', 'start')
    d.text(350, y, 'mouth', 'f', 'start')
    d.text(400, y, 'name in the library', 'd', 'start')
    d.arrow((570, y - 4), (606, y - 4))
    d.text(614, y, 'sound', 'd', 'start')
    d.arrow((690, y - 4), (726, y - 4), kind='c')
    d.text(734, y, 'control', 'd', 'start')
    d.save('vibebrass-model.svg')


def library():
    d = Drawing(724, 'The functions and the files of vibebrass.lib',
                'trumpet.dsp and the other instruments call brass_ui, stage.dsp calls stage_ui: both add controls to player, which plays brass with the gestures '
                'of a key; stage_ui also calls soloist, a room for one musician. The programs of the plugin and of the page call brass, the noises and room '
                'with the controls of host.lib. brass is made of lips, mouthpipe, steepen and bells. The numbers of an instrument and those of the halls are '
                'in libraries of their own.')
    d.band(10, 98, 1, 'Programs')
    d.box(34, 42, 250, 54, 'Five instruments to play', 'f:trumpet.dsp … tuba.dsp')
    d.box(314, 42, 220, 54, 'One in a hall', 'f:stage.dsp')
    d.box(564, 42, 410, 54, 'Plugin and web page', 'f:trumpet_host.dsp …, seat.dsp, hall.dsp; host.lib')
    d.band(134, 100, 2, 'Instruments to play')
    d.box(34, 168, 250, 50, 'brass_ui', 'its controls')
    d.box(314, 168, 220, 50, 'stage_ui', 'its controls, and those of a hall')
    d.arrow((219, 96), (219, 168))
    d.arrow((424, 96), (424, 168))
    d.band(260, 104, 3, 'Instruments and halls')
    d.box(34, 294, 250, 54, 'player', 'f:key, gate, breath …')
    d.box(314, 294, 220, 54, 'soloist', 'one musician in a room')
    d.box(564, 294, 190, 54, 'brass', 'without hands', key=True)
    d.box(784, 294, 190, 54, 'room', 'seat and reverb', key=True)
    d.arrow((219, 218), (219, 294))
    d.arrow((359, 218), (359, 246), (259, 246), (259, 294))
    d.arrow((459, 218), (459, 294))
    d.arrow((659, 96), (659, 294))
    d.arrow((879, 96), (879, 294))
    d.arrow((84, 348), (84, 376), (609, 376), (609, 348))
    d.arrow((534, 321), (549, 321), (549, 280), (829, 280), (829, 294))
    d.band(390, 190, 4, 'Parts')
    for i, (name, what) in enumerate((('lips', 'and the cup'), ('mouthpipe', 'cells of air'), ('steepen', 'the brassy tube'), ('bells', 'and their mutes'))):
        d.box(34 + 240 * i, 424, 220, 54, name, what)
        d.arrow((144 + 240 * i, 400), (144 + 240 * i, 424))
    d.arrow((709, 348), (709, 400), head=False)
    d.arrow((144, 400), (864, 400), head=False)
    d.box(34, 508, 220, 54, 'brightness, behindBell', 'filters of the sound')
    d.box(274, 508, 460, 54, 'valveKnock(Of), slideNoise, slideRustle, breath', 'noises, for player and for a host')
    d.box(754, 508, 220, 54, 'loudness, balance, softEnd', 'from Pa to a signal')
    d.band(606, 74, 5, 'Data')
    d.box(120, 616, 530, 54, 'The numbers I of each instrument, for 96 kHz', 'f:trumpet.lib, horn.lib, tenor_trombone.lib, bass_trombone.lib, tuba.lib')
    d.box(680, 616, 294, 54, 'The four halls', 'f:halls.lib')
    d.arrow((34, 706), (70, 706))
    d.text(78, 710, 'calls', 'd', 'start')
    d.save('vibebrass-library.svg')


model()
library()
