"""Source and package inventory for the Level B generation check."""

from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
import re


BIF_REXX = Path('lib/rxfnsb/rexx')
BIF_RXAS = Path('lib/rxfnsb/rxas')
LEVEL_L = Path('lib/rxfnsl')
LANGTOOLS = Path('langtools')
COMPILERS = Path('research/level-l/compilers')
RESEARCH = Path('research/level-l/toolchain')
RESEARCH_LIB = RESEARCH / 'lib/rxfnsl'
UNICODE_DATA = Path('lib/rxfnsb/unicode/data/unicode-17.0.0')
ADDRESS = '_rxvml_address_native'

# These sources are outside the owning library selectors. The ADDRESS bridge
# is assembled as a declaration input. The alternate implementations duplicate
# shipped exports, and the historic test programs are standalone fixtures.
INACTIVE = {
    BIF_REXX: {'fail', 'test'},
    BIF_RXAS: {ADDRESS, 'dectest', 'testbifs', 'pos', 'lastpos', 'words'},
}

SOURCE_MARKER = re.compile(r"/\*|'(?:[^']|'')*'|\"(?:[^\"]|\"\")*\"")
COMMENT_EDGE = re.compile(r'/\*|\*/')
NAME = r'[\w?]+'
NAMESPACE = re.compile(r'^\s*namespace\s+(' + NAME + r')(?:\s+expose\s+([^\n]+))?', re.M)
IMPORT = re.compile(r'^\s*import\s+(' + NAME + r')', re.M)
DECLARATION = re.compile(r'^\s*(' + NAME + r')\s*:\s*\w+', re.M)
CALL = re.compile(r'\bcall\s+(' + NAME + r')|(' + NAME + r')\s*\(')


def metadata_text(source):
    """Mask literals and balanced block comments for inventory hints only."""
    source = source.lower()
    pieces = []
    position = 0
    while match := SOURCE_MARKER.search(source, position):
        pieces.append(source[position:match.start()])
        end = match.end()
        if match[0] == '/*':
            depth = 1
            while depth:
                edge = COMMENT_EDGE.search(source, end)
                if not edge:
                    raise ValueError('unterminated block comment while reading generation inventory')
                end = edge.end()
                depth += 1 if edge[0] == '/*' else -1
        pieces.append(re.sub(r'[^\n]', ' ', source[match.start():end]))
        position = end
    pieces.append(source[position:])
    return re.sub(r',[ \t]*\n[ \t]*', ' ', ''.join(pieces))


def cmake_members(root, folder, variable, suffix):
    """Read the owning, literal list of library member stems."""
    cmake = (root / folder / 'CMakeLists.txt').read_text(encoding='utf-8')
    text = re.sub(r'#[^\n]*', '', cmake)
    match = re.search(r'^set\(' + variable + r'\s+([^)]*)\)', text, re.M)
    if not match:
        raise ValueError(f'missing {variable} inventory in {folder}')
    stems = tuple(name.removesuffix(suffix) for name in match[1].split())
    if len(stems) != len(set(stems)) or any(not re.fullmatch(r'\w+', stem) for stem in stems):
        raise ValueError(f'invalid {variable} inventory in {folder}')
    return stems


@dataclass(frozen=True)
class Unit:
    component: str
    name: str
    source: Path
    dependencies: tuple = ()
    grammar: tuple = ()

    @property
    def key(self):
        return f'{self.component}/{self.name}'


def library_units(root):
    """Find the waves for same-generation BIF compilation.

    The compiler checks every declaration and call. These source references
    choose already-produced import images and provide a deterministic order.
    """
    rexx_names = cmake_members(root, BIF_REXX, 'BIFS', '.crexx')
    rxas_names = cmake_members(root, BIF_RXAS, 'RXASBINS', '.rxbin')
    for folder, names, suffix in ((BIF_REXX, rexx_names, '.crexx'), (BIF_RXAS, rxas_names, '.rxas')):
        expected = set(names) | INACTIVE[folder]
        actual = {source.stem for source in (root / folder).glob('*' + suffix)}
        if expected != actual or set(names) & INACTIVE[folder]:
            raise ValueError(f'{folder} inventory changed, missing {sorted(expected - actual)}, '
                             f'new {sorted(actual - expected)}')

    texts = {}
    exports = defaultdict(dict)
    for name in rexx_names:
        text = metadata_text((root / BIF_REXX / (name + '.crexx')).read_text(encoding='utf-8'))
        texts[name] = text
        declaration = NAMESPACE.search(text)
        if declaration and declaration[2]:
            for symbol in declaration[2].split():
                if symbol in exports[declaration[1]]:
                    raise ValueError(f'duplicate {declaration[1]}.{symbol} in library sources')
                exports[declaration[1]][symbol] = name
    # The two maintained hand-authored inputs act as _rxsysb declaration
    # providers at compile time. Only the elapsed implementation is linked.
    for name in (*rxas_names, ADDRESS):
        source = (root / BIF_RXAS / (name + '.rxas')).read_text(encoding='utf-8')
        for namespace, symbol in re.findall(r'(?m)^\s*\.meta\s+"(\w+)\.(\w+)"\s*=\s*"b"', source):
            exports[namespace][symbol] = name
    units = [Unit('library', name, BIF_RXAS / (name + '.rxas')) for name in (*rxas_names, ADDRESS)]
    for name, text in texts.items():
        namespace = NAMESPACE.search(text)
        explicit = set(IMPORT.findall(text))
        namespaces = explicit | ({namespace[1]} if namespace else set())
        local = set(DECLARATION.findall(text))
        calls = {first or second for first, second in CALL.findall(text)} - local
        # Qualified calls fall within the same scoped lookup. ADDRESS bridge
        # methods use ordinary typed call declarations from the RXAS input.
        dependencies = set()
        for space in sorted(namespaces):
            providers = {exports[space][call] for call in calls if call in exports[space]}
            if not providers and space in explicit:
                if not exports[space]:
                    raise ValueError(f'{name}: unknown imported library namespace {space}')
                providers.add(next(iter(exports[space].values())))
            dependencies.update(providers - {name})
        units.append(Unit('library', name, BIF_REXX / (name + '.crexx'),
                          tuple('library/' + dep for dep in sorted(dependencies))))
    return units, tuple('library/' + name for name in (*rexx_names, *rxas_names))


def source_inventory(root):
    units, library_members = library_units(root)
    packages = {'library': library_members}
    namespace_maps = {'ordinary': {'rxfnsb': '@library', '_rxsysb': '@library', 'rxfs': '@rxfs'}}
    rex = []

    def add(component, folder, names, *, variant='ordinary'):
        lookup = namespace_maps[variant]
        member_keys = []
        for name in names:
            source = folder / (name + '.crexx')
            text = metadata_text((root / source).read_text(encoding='utf-8'))
            unit = Unit(component, name, source)
            namespace = NAMESPACE.search(text)
            if namespace:
                if namespace[1] in lookup and variant == 'ordinary':
                    raise ValueError(f'{source}: duplicate namespace {namespace[1]}')
                lookup[namespace[1]] = unit.key
            rex.append((unit, tuple(IMPORT.findall(text)), variant))
            member_keys.append(unit.key)
        return tuple(member_keys)

    def directory(component, folder, *, variant='ordinary'):
        names = sorted(p.stem for p in (root / folder).glob('*.crexx'))
        if not names:
            raise ValueError(f'{folder}: empty Level B source directory')
        return add(component, folder, names, variant=variant)

    def special(unit):
        units.append(unit)
        namespace_maps['ordinary'][unit.name] = unit.key
        return unit.key

    packages['rxfnsl'] = (
        *directory('rxfnsl', LEVEL_L / 'rexx'),
        special(Unit('rxfnsl', 'lllextransport', LEVEL_L / 'rexx/lllextransport.rxas')),
        special(Unit('rxfnsl', 'lludata', Path('generated/lludata.crexx'), ('@library',))),
    )
    add('tools', LEVEL_L / 'unicode', ('generate-properties',))
    packages['rxfnsl-rxas'] = (
        special(Unit('rxfnsl-rxas', 'llrxascatalog', Path('generated/llrxascatalog.crexx'), ('@library',))),
        *directory('rxfnsl-rxas', LEVEL_L / 'rxas'),
    )
    packages['rxfnsl-analysis'] = directory('rxfnsl-analysis', LEVEL_L / 'analysis')

    add('common', LANGTOOLS / 'common', ('llbinmeta', 'llfileoutput', 'llrxastext'))
    special(Unit('rxlang', 'llsyntax', LANGTOOLS / 'grammar/levell.levell'))
    add('rxlang', LANGTOOLS / 'rexx', ('llfront', 'llgenerate'))
    add('rxlang', LANGTOOLS, ('rxlang',))

    special(Unit('llrxc-b', 'llbgrammar', COMPILERS / 'levelb/levelb.rxl'))
    add('llrxc-b', COMPILERS / 'common', ('llscalar',))
    directory('llrxc-b', COMPILERS / 'levelb')

    add('llrxlink', LANGTOOLS / 'rxlink', ('llrxlink-cli',))
    special(Unit('rrxas-io', 'rrxasgrammar', RESEARCH_LIB / 'target/io/rxas.rxl',
                 grammar=('--records', 'compact', '--limit', 'dfa.states=16384', '--lexer-workers', '4')))
    # Research intentionally substitutes two namespaces for the ordinary
    # variants. A given import or runtime closure only sees one provider.
    namespace_maps['research'] = dict(namespace_maps['ordinary'])
    directory('rrxas-analysis', RESEARCH_LIB / 'analysis', variant='research')
    directory('rrxas-rxas', RESEARCH_LIB / 'rxas', variant='research')
    directory('rrxas-target', RESEARCH_LIB / 'target', variant='research')
    directory('rrxas-io', RESEARCH_LIB / 'target/io', variant='research')
    add('rrxas', RESEARCH / 'langtools/rxas', ('rrxas-cli',), variant='research')

    for unit, imports, variant in rex:
        lookup = namespace_maps[variant]
        try:
            deps = tuple(dict.fromkeys(lookup[name] for name in imports))
        except KeyError as error:
            raise ValueError(f'{unit.source}: missing namespace {error.args[0]} in {variant} inventory') from error
        units.append(Unit(unit.component, unit.name, unit.source, deps))
    return {unit.key: unit for unit in units}, packages
