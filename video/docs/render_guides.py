"""Refresh tracked stills and silent clips with the module shaders. Requires ModernGL, Pillow and FFmpeg."""
from pathlib import Path
import subprocess
import moderngl
from PIL import Image

docs = Path(__file__).resolve().parent
src = docs.parent / 'src'
out = docs / 'visual'
out.mkdir(exist_ok=True)
ctx = moderngl.create_standalone_context()
size = (480, 270)
target = ctx.simple_framebuffer(size)
probe = ctx.simple_framebuffer((1, 1), dtype='f4')
advance = ctx.texture((1, 1), 4, dtype='f4')
advance.use(1)


def shader(name):
    return (src / (name + '.glsl.hpp')).read_text().split('R"GLSL(')[1].split(')GLSL"')[0]


def program(body):
    p = ctx.program(vertex_shader="""#version 130
        varying vec2 uv;
        void main(){
            uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
            gl_Position = vec4(uv * 2. - 1., 0., 1.);
        }""", fragment_shader=shader('field_header') + body)
    p['size'].value = size
    return p, ctx.vertex_array(p, [])


def frame(vao):
    target.use()
    vao.render(vertices=3)
    return Image.frombytes('RGB', size, target.read()).transpose(Image.Transpose.FLIP_TOP_BOTTOM)


def still(name, image):
    image.save(out / (name + '.webp'), quality=93, method=5)


def patterns():
    source = (src / 'shaders.cpp').read_text(encoding='utf8')
    functions = ''.join(head + source.split(head)[1].split('}')[0] + '}\n'
                        for head in ('vec2 rotate(', 'vec3 palette('))
    body = source.split('if (mode == 0) {')[1].split('} else if')[0]
    p, vao = program(functions + 'void main(){ vec3 color;' + body + 'gl_FragColor=vec4(color,1.);}')
    p['controls'].value = (8, 0, .12)
    for i in range(3):
        p['shape'].value = i
        still(f'pattern{i}', frame(vao))


def volume():
    p, vao = program(shader('volume'))
    p['fourth'].value = 1
    for fractal, module in enumerate(('DistanceField3D', 'Fractal')):
        lines = (docs / 'volume' / (module + '.txt')).read_text(encoding='utf8').splitlines()
        defaults = [float(line.split('\t')[7]) for line in lines[1:49]]

        def render(shape, op=0, palette=0, path=0, phase=0, overrides=None):
            values = defaults.copy()
            for index, value in (overrides or {}).items():
                values[index] = value
            p['fieldParams'].value = [(v, 0, v, v) for v in values] + [(0, 0, 0, 0)] * 5
            p['shape'].value = shape
            p['signalOptions'].value = (fractal, 1, op, path)
            p['controls'].value = (phase, 0, palette)
            p['hasFourth'].value = False
            if path == 1:
                probe.use()
                p['extra'].value = 1
                vao.render(vertices=3)
                advance.write(probe.read(components=4, dtype='f4'))
                p['hasFourth'].value = True
            p['extra'].value = 0
            return frame(vao)

        if not fractal:
            for i in range(7):
                still(f'op{i}', render(0, i, overrides={3: -.32, 9: .42, 46: 0}))
            still('box', render(0, 6, overrides={3: -.32, 9: .42, 47: 1}))
        for i in range(5):
            still(f'{module}-palette{i}', render(0 if fractal else 2, palette=i))

        for path in range(4):
            name = f'{module}-path{path}'
            args = ['ffmpeg', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
                    '-s', '480x270', '-r', '24', '-i', '-', '-an', '-c:v', 'libvpx-vp9',
                    '-threads', '4', '-cpu-used', '4', '-crf', '27', '-b:v', '0',
                    '-pix_fmt', 'yuv420p', str(out / (name + '.webm'))]
            with subprocess.Popen(args, stdin=subprocess.PIPE) as encoder:
                for n in range(72):
                    image = render(2 if fractal else 9, path=path, phase=n / 72,
                                   overrides={21: 9, 22: 6, 24: 3.8})
                    if not n:
                        still(name, image)
                    encoder.stdin.write(image.tobytes())
            if encoder.returncode:
                raise RuntimeError(name)


if __name__ == '__main__':
    patterns()
    volume()
