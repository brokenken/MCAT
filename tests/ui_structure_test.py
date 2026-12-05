from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
cmake = (root / 'CMakeLists.txt').read_text(encoding='utf-8-sig')
qml = list((root / 'ui').rglob('*.qml'))
js = list((root / 'ui').rglob('*.js'))
files = qml + js
names = [p.name for p in files]
assert len(names) == len(set(names)), 'flat QML resource aliases must be unique'
for p in files:
    assert p.relative_to(root).as_posix() in cmake, f'missing CMake QML file: {p}'
for p in qml:
    s = p.read_text(encoding='utf-8-sig')
    for name in re.findall(r'import\s+"([^"\n]+\.js)"', s):
        assert name in names, (p, name)
    for name in re.findall(r'"qrc:/mcat/([^"\n]+\.(?:png|svg))"', s):
        asset = root / 'ui/assets' / name
        assert asset.is_file(), f'missing asset {asset}'
        assert asset.relative_to(root).as_posix() in cmake, f'unregistered asset {asset}'
    # Shared component instances must explicitly receive their state object.
    for m in re.finditer(
            r'\b(Card|Small|ActionButton|McatField|McatSwitch|PowerButton|SpeedChart|NavButton|PageStack|ProfileRow)\s*\{',
            s):
        if m.start() == s.find(m.group(0)) and p.stem == 'ProfileRow' and m.group(1) == 'Card':
            continue  # root inherits Card's required property
        assert re.search(r'\bui\s*:', s[m.end():m.end() + 350]), (p, m.group(1))
main = (root / 'ui/Main.qml').read_text(encoding='utf-8-sig')
assert len(main.splitlines()) < 100
for page in ('Home', 'Profiles', 'Routing', 'Subscription', 'Settings', 'Journal'):
    assert f'{page}Page {{' in (root / 'ui/common/PageStack.qml').read_text(encoding='utf-8-sig')
for icon in ('home', 'layers', 'route', 'key', 'settings', 'journal'):
    for suffix in ('', '-active'):
        name = f'ui/assets/icons/{icon}{suffix}.png'
        assert (root / name).is_file() and name in cmake
print(f'PASS: {len(qml)} QML files, {len(js)} JS files, module registration and assets')
