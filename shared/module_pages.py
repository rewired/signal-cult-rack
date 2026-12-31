"""Build standalone, script-free Rack module references from the assembled manuals."""
from collections import defaultdict
from html import escape
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urlsplit

from kit.website import landing

ROOT = Path(__file__).resolve().parent
PROJECT = ROOT.parent
SITE = ROOT / '_site'
PATCHPORT = {'PluginHost': 'host', 'CVSidecar': 'cv', 'AudioOut': 'out', 'TriggerNotes': 'notes'}


def read(path):
    return json.loads(path.read_bytes())


def catalog(products):
    modules = {}
    paths = set()
    # Imprint belongs to Video but shares the Particles manual under Audio.
    video = landing.video_module_slugs()
    for package in ('plugin.json', 'patchport/plugin.json'):
        for item in read(PROJECT / package)['modules']:
            slug = item['slug']
            if package == 'plugin.json':
                url = item['manualUrl']
                if not url.startswith(products['homeUrl']):
                    raise ValueError(url)
                route = url[len(products['homeUrl']):]
            else:
                route = 'patchport/#' + PATCHPORT[slug]
            product = 'video' if slug in video else route.partition('/')[0]
            key = re.sub(r'([a-z0-9])([A-Z])', r'\1-\2', slug).lower()
            path = f'modules/{key}/'
            if (slug in modules or path in paths or not re.fullmatch('[a-z0-9-]+', key)
                    or product not in products['products'] or not re.fullmatch(r'[a-z0-9/-]+/#[\w-]+', route)):
                raise ValueError(f'Invalid or duplicate module route {slug}: {route}')
            paths.add(path)
            modules[slug] = dict(item, path=path, product=product, route=route)
    return modules


def render(products, path, title, description, body):
    target = SITE / path / 'index.html'
    target.parent.mkdir(parents=True, exist_ok=True)
    metadata = dict(title=title, description=description, path=path,
                    image='assets/share.jpg', alt='Signal Cult for VCV Rack')
    shell = (ROOT / 'guide.in.html').read_text('utf8')
    shell = shell.replace('<base href="../">', '<base href="' + '../' * path.count('/') + '">')
    shell = shell.replace('@@CONTENT@@', body)
    page = landing.render(shell, products, metadata=metadata, navigation=(
        '<a href="modules/">Modules</a><a href="specifications/">Specs</a>'
        '<a href="./#combined">Download</a>'))
    page = page.replace('href="#main"', f'href="{path}#main"')
    target.write_bytes(page.encode())


def build():
    products = read(ROOT / 'kit/docs/products.json')
    modules = catalog(products)
    routes = {key: item['route'] for key, item in modules.items()}
    chapters = json.loads(subprocess.check_output(
        ['node', ROOT / 'module_chapters.cjs'], cwd=PROJECT,
        input=json.dumps(routes).encode()))
    groups = defaultdict(list)
    shortcuts = {}
    for slug, item in modules.items():
        chapter = chapters[slug]
        product = item['product']
        key = item['path'].split('/')[1]
        readable = re.sub('[^a-z0-9]+', '-', item['name'].lower().replace('+', ' plus ')).strip('-')
        for stem in {key, readable, slug.lower()}:
            alias = f'{product}/{stem}.html'
            if shortcuts.setdefault(alias, item['route']) != item['route']:
                raise ValueError(f'Ambiguous module shortcut: {alias}')
        label = escape(products['products'][product]['fullName'])
        name = escape(item['name'])
        route = escape(item['route'])
        folder = urlsplit(route).path
        image = chapter['image']
        owner, _, subfolder = folder.partition('/')
        asset = PROJECT / owner / '_site' / subfolder / image
        if not image.startswith('assets/') or not asset.is_file():
            raise ValueError(f'Missing panel for {slug}: {image}')
        description = item['description'].rstrip('.') + '.'
        groups[product].append((name, item['path'], escape(description)))
        lead = escape(chapter['lead'])
        intro = '' if lead.rstrip('.') == escape(description).rstrip('.') else f'<p>{lead}</p>'
        details = ''
        if chapter['points']:
            rows = ''.join(
                f'<dt><a href="{route}/{pin}">{i} · {escape(title)}</a></dt><dd>{escape(text)}</dd>\n'
                for i, (title, text, pin) in enumerate(chapter['points'], 1))
            details = f'<h2>Panel guide</h2><dl>{rows}</dl>'
        if slug == 'Plate4P':
            details += '''<h2>Organize a long row</h2>
<p>Put a Plate 4P immediately before the first module of your drum section. Double-click the plate and name it Drums. Put another plate before the bass voice and name it Bass.</p>
<p>Right-click Drums and choose Select row. Rack selects the Drums plate and the modules to its right, stopping just before Bass. Without another plate on that row, the selection continues to the end of the row.</p>
<p>Open Jump to and choose Bass to move the viewport to the second section. Give each plate a distinct accent to help you spot the sections when zoomed out. Dim the rack and the two bars keep a soft glow in the selected color.</p>'''
        if chapter.get('docking'):
            details += f'<h2>Docking</h2><p>{escape(chapter["docking"])}</p>'
            details += '''<h2>Recall a second look</h2>
<p>Store a look on pad 1 of Scenes. Change a learned video control, press STORE on Scenes and choose the first pad on the expander. Recall the two pads in turn and watch the control return to its saved values.</p>
<p>Scenes keeps the settings by pad number. Removing an expander leaves those settings in the patch. Rearranging expanders changes which numbered scenes their pads recall.</p>'''
        if chapter['exercise']:
            details += '<h2>Try it in Rack</h2><p>' + escape(chapter['exercise']) + '</p>'
        body = f"""
<section class="reference {product}">
  <div class="label"><i></i><a href="modules/#{product}">{label}</a> / VCV Rack 2</div>
  <h1>{name}</h1>
  <p class="intro">{escape(description)}</p>
  <div class="reference-grid">
    <aside><a href="{route}"><img src="{folder}{escape(image)}" alt="{name} panel in VCV Rack"></a>
      <a href="{route}">Open the interactive manual →</a></aside>
    <div>{intro}{details}
      <p><a href="modules/#{product}">All {label} modules →</a></p>
    </div>
  </div>
</section>"""
        render(products, item['path'], f"{item['name']} · {label} for VCV Rack 2",
               f"{item['name']} for VCV Rack 2. {description}", body)

    body = ['<div class="label"><i></i>Signal Cult / VCV Rack 2</div><h1>Module index</h1>',
            '<p class="intro">Audio, Video and Link install together. Patchport is a separate Windows plugin.</p>']
    links = []
    for key in products['products']:
        if key not in groups:
            continue
        label = escape(products['products'][key]['name'])
        links.append(f'<a href="modules/#{key}">{label} ({len(groups[key])})</a>')
        body.append(f'<section class="reference {key}" id="{key}"><h2>{label}</h2><ul>')
        for name, path, text in sorted(groups[key], key=lambda row: row[0].casefold()):
            body.append(f'<li><a href="{path}">{name}</a><p>{text}</p></li>')
        body.append('</ul></section>')
    body.insert(2, '<div class="actions">' + ''.join(links) + '</div>')
    render(products, 'modules/', 'Module index · Signal Cult for VCV Rack 2',
           'Browse Signal Cult Audio, Video, Link and Patchport by module. Read panel guides and open interactive Rack manuals.', '\n'.join(body))
    output = ROOT / 'build/module-shortcuts.json'
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(shortcuts, sort_keys=True), encoding='utf8')
    print(f'{len(modules)} static module pages, {len(shortcuts)} shortcuts')


if __name__ == '__main__':
    build()
