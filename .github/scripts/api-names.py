#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Map every public name of libngui to its name after the switch (ADR-134).

The switch to the names of CONVENTION.md (ADR-134) renames the whole public
API. This script writes the mapping, old name to new name, for two readers:

- docs/naming/api-names.md, for the review of the names the rules cannot
  give (keyword clashes, merged names, renamed Haiku names) and of the
  namespace and header of every type;
- docs/naming/api-names.json, for the programs that use NewGUI (Beezer,
  CapitalBe, NewGUI-macOS-Liquid-Glass): their migration rewrites their code
  from it.

It installs a configured build tree into a temporary prefix, so that only
installed headers count, and reads their declarations from clang's JSON
syntax tree; macros come from the headers' #define lines. Private members
are left out: they are not API.

usage: api-names.py [--build build/skia] [--clang clang++-20]

The build tree needs every feature (preset skia), or the headers of the
missing ones are not installed and their names are missing from the table.
It must be built from the old names: the tables below name the headers as
they were before step 3 of ADR-134 moved them. After that step, run it on a
checkout of the commit before the moves ("Rename the files after the
template's rules").
"""
import argparse
import collections
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[2]

# --- reading the installed headers ------------------------------------------

KINDS = {'NamespaceDecl', 'CXXRecordDecl', 'EnumDecl', 'EnumConstantDecl',
         'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl', 'FieldDecl',
         'VarDecl', 'TypedefDecl', 'TypeAliasDecl', 'ClassTemplateDecl',
         'FunctionTemplateDecl', 'TypeAliasTemplateDecl', 'ConceptDecl',
         'ClassTemplatePartialSpecializationDecl'}
FUNCTION_KINDS = {'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl',
                  'CXXDestructorDecl', 'CXXConversionDecl'}
TEMPLATE_KINDS = {'ClassTemplateDecl', 'FunctionTemplateDecl',
                  'TypeAliasTemplateDecl'}
RECORD_KINDS = {'CXXRecordDecl', 'ClassTemplatePartialSpecializationDecl'}


def _locs(loc):
    """The location dicts of a loc, in the order the dumper prints them."""
    if 'spellingLoc' in loc or 'expansionLoc' in loc:
        return [loc.get('spellingLoc', {}), loc.get('expansionLoc', {})]
    return [loc]


class Reader:
    """Walks clang's JSON dump. The dumper names a file only where it
    changes, so the walk keeps the file of the last location it printed."""

    def __init__(self, include_dir):
        self.inc = str(include_dir)
        self.file = None
        self.decls = {}

    def _file_of(self, node):
        own = None
        seq = _locs(node.get('loc', {}))
        rng = node.get('range', {})
        for i, loc in enumerate(seq + _locs(rng.get('begin', {}))
                                + _locs(rng.get('end', {}))):
            if 'file' in loc:
                self.file = loc['file']
            if i == len(seq) - 1:
                own = self.file
        return own or self.file or ''

    def walk(self, node, scope, access, in_record):
        path = self._file_of(node)
        kind, name = node.get('kind'), node.get('name')
        if node.get('isImplicit'):
            return
        header = (path[len(self.inc) + 1:]
                  if path.startswith(self.inc + '/') else None)
        access = node.get('access', access)
        if kind in KINDS and name and header:
            entry = self.decls.setdefault(
                ('::'.join(scope + [name]), kind),
                {'name': name, 'scope': '::'.join(scope), 'kind': kind,
                 'access': access, 'header': header, 'virtual': False,
                 'defined': False})
            if kind in ('CXXRecordDecl', 'EnumDecl') and \
                    node.get('completeDefinition'):
                entry['header'] = header
                entry['defined'] = True
            entry['virtual'] |= bool(node.get('virtual'))
        if (access == 'private' and in_record) or kind in FUNCTION_KINDS:
            return  # private members, parameters and bodies are not API
        inner_scope, inner_access = scope, access
        if name and kind in {'NamespaceDecl', 'EnumDecl'} | RECORD_KINDS:
            inner_scope = scope + [name]
            if kind in RECORD_KINDS:
                inner_access = ('private' if node.get('tagUsed') == 'class'
                                else 'public')
        for child in node.get('inner', []):
            if child.get('kind') == 'AccessSpecDecl':
                inner_access = child.get('access')
            elif kind in TEMPLATE_KINDS:
                self.walk(child, scope, access, in_record)
            else:
                self.walk(child, inner_scope, inner_access,
                          kind in RECORD_KINDS)


def read_api(build_dir, clang):
    with tempfile.TemporaryDirectory() as prefix:
        subprocess.run(['cmake', '--install', str(build_dir), '--prefix',
                        prefix], check=True, stdout=subprocess.DEVNULL)
        inc = Path(prefix, 'include').resolve()
        headers = sorted(p.relative_to(inc).as_posix()
                         for p in inc.rglob('*.hpp'))
        vcpkg = next(Path(build_dir, 'vcpkg_installed').glob('*/include'))
        res = subprocess.run(
            [clang, '-std=c++23', '-DNGUI_STATIC_DEFINE', f'-I{inc}',
             f'-isystem{vcpkg.resolve()}', '-fsyntax-only', '-x', 'c++', '-',
             '-Xclang', '-ast-dump=json', '-Xclang', '-ast-dump-filter=ngui'],
            input=''.join(f'#include <{h}>\n' for h in headers),
            capture_output=True, text=True, check=False)
        if res.returncode:
            sys.exit(res.stderr[:4000])
        # One JSON object per top-level declaration, each after a line
        # "Dumping <name>:".
        text = '\n'.join(line for line in res.stdout.splitlines()
                         if not line.startswith('Dumping '))
        reader, decoder, pos = Reader(inc), json.JSONDecoder(), 0
        while True:
            while pos < len(text) and text[pos].isspace():
                pos += 1
            if pos >= len(text):
                break
            obj, pos = decoder.raw_decode(text, pos)
            reader.walk(obj, [], 'public', False)
        for h in headers:
            for m in re.finditer(r'^\s*#\s*define\s+([A-Za-z_]\w*)',
                                 (inc / h).read_text(), re.M):
                reader.decls.setdefault((m.group(1), 'macro'), {
                    'name': m.group(1), 'scope': '', 'kind': 'macro',
                    'access': 'public', 'header': h, 'virtual': False,
                    'defined': True})
    return list(reader.decls.values()), headers


# --- the rules of CONVENTION.md section 5 and ADR-134 --------------------------


def snake(name):
    """CamelCase -> lower_case; an acronym run is one word (IPAExtensions)."""
    name = name.replace('UInt', 'Uint').replace('RRect', 'Rrect')
    # Product names that are one word: Blend2D, GoogleTest's GTest,
    # lunasvg, AccessKit, DirectWrite, libFuzzer.
    for word in ('Blend2D', 'GTest', 'LunaSvg', 'AccessKit', 'DirectWrite',
                 'LibFuzzer'):
        name = name.replace(word, word[0] + word[1:].lower())
    name = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', name)
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    return name.lower()


def acronyms_as_words(name):
    """MessageID -> MessageId (ADR-130)."""
    return re.sub(r'([A-Z])([A-Z]+)(?=[A-Z][a-z]|[0-9]|$)',
                  lambda m: m.group(1) + m.group(2).lower(), name)


def without_scope_prefix(name):
    """fName, kName, gName, sName -> Name."""
    m = re.match(r'^[fkgs]([A-Z].*)$', name)
    return m.group(1) if m else name


def type_name(name):
    if re.match(r'^B[A-Z]', name):
        name = name[1:]
    return acronyms_as_words(name)


# Haiku names that read badly without Haiku (ADR-130).
RENAMED_TYPES = {
    'ngui::BStringView': 'Label',
    'ngui::BTextControl': 'TextField',
    'ngui::BBox': 'GroupBox',
    'ngui::BSeparatorView': 'Separator',
    'ngui::BColorWhich': 'ColorRole',
    'ngui::BCursorID': 'StandardCursor',
}
RENAMED_HEADERS = {'StringView': 'Label', 'TextControl': 'TextField',
                   'Box': 'GroupBox', 'SeparatorView': 'Separator'}

# Namespaces by subject (ADR-130); headers in gfx/, platform/, svg/, test/
# and text/ keep their directory's namespace.
AREA = {}
for _area, _headers in {
    'widgets': '''AbstractSpinner Alert Box Button ChannelControl ChannelSlider
        CheckBox ColorControl ColorWell ColumnListView ColumnTypes Control
        DecimalSpinner FilePanel ListItem ListView Menu MenuBar MenuField
        MenuItem OptionControl OptionPopUp OutlineListView PictureButton
        PopUpMenu RadioButton ScrollBar ScrollView SeparatorItem SeparatorView
        Slider Spinner StatusBar StringItem StringView Switch TabView
        TextControl TextView ToolTip''',
    'text': 'Font TextLayout TextSystem UnicodeBlock',
    'layout': '''AbstractLayout AbstractLayoutItem CardLayout CardView
        GridLayout GridView GroupLayout GroupView Layout LayoutBuilder
        LayoutContext LayoutItem LayoutUtils SpaceLayoutItem SplitView
        TwoDimensionalLayout''',
    'locale': 'Catalog DateFormat LocaleRoster NumberFormat',
    'look': '''BeLook ControlLook FlatLook HaikuLook LookPlugin LookRegistry
        Material Palette WindowDecorator''',
    'gfx': 'Bitmap IconUtils Picture Polygon Shape',
    'print': 'PrintJob SkiaPrintService',
    'accessibility': 'Accessibility',
    'remote': 'RemoteControl Recording',
}.items():
    for _h in _headers.split():
        AREA[f'libngui/{_h}.hpp'] = _area

# Declarations that leave the area of their header (ADR-130's table).
AREA_OF_NAME = {
    'ngui::BAlignment': 'layout',
    'ngui::BOrientation': 'layout',
    'ngui::BHorizontalAlignment': 'layout',
    'ngui::BVerticalAlignment': 'layout',
}

# The extension API (ADR-130): what one implements rather than calls.
EXTENSION = {'libngui/gfx/extension/backend.hpp', 'libngui/gfx/extension/native_window.hpp',
             'libngui/platform/extension/platform.hpp', 'libngui/look/extension/look_plugin.hpp'}

NAMESPACES = {
    'ngui::BLayoutBuilder': 'ngui::layout::builder',
    'ngui::BLayoutBuilder::internal': 'ngui::layout::details',
    'ngui::detail': 'ngui::<area>::details',
    'ngui::remote::detail': 'ngui::remote::details',
    'ngui::platform::sdl3': 'ngui::platform::details',
}

KEYWORDS = set('''alignas alignof and and_eq asm auto bitand bitor bool break
    case catch char char8_t char16_t char32_t class compl concept const
    consteval constexpr constinit const_cast continue co_await co_return
    co_yield decltype default delete do double dynamic_cast else enum
    explicit export extern false float for friend goto if inline int long
    mutable namespace new noexcept not not_eq nullptr operator or or_eq
    private protected public register reinterpret_cast requires return short
    signed sizeof static static_assert static_cast struct switch template
    this thread_local throw true try typedef typeid typename union unsigned
    using virtual void volatile wchar_t while xor xor_eq'''.split())
# Lowercase macros a lower_case name can meet: <windows.h> (min, max, small,
# near, far, interface), glibc's <sys/sysmacros.h> (major, minor), the C
# library's own, and unix/linux, which GNU mode predefines.
MACROS = set('''min max small near far interface hyper pascal cdecl major
    minor makedev unix linux errno stdin stdout stderr assert offsetof
    setjmp va_arg va_start va_end isnan isinf signbit fpclassify
    alloca'''.split())
# Names of the standard's protocols stay what the standard requires.
KEEP = set('''begin end cbegin cend rbegin rend size empty data value_type
    iterator const_iterator lock unlock try_lock swap hash difference_type
    iterator_category pointer reference'''.split())
STD_INT = {f'{u}int{n}': f'std::{u}int{n}_t' for u in ('', 'u')
           for n in (8, 16, 32, 64)}

# Names the rules cannot give, each a proposal for the review of ADR-134:
# old qualified name -> (new last component or None for removed, reason).
SPECIAL = {}
for _c in '''Clock VectorIconRenderer BLocaleRoster LookRegistry Palette
        BPrintService TextSystem gfx::BackendRegistry gfx::ImageRegistry
        platform::PlatformRegistry'''.split():
    SPECIAL[f'ngui::{_c}::Default'] = (
        'get_default', 'keyword default; the pair of set_default(), as '
        'std::pmr::get_default_resource()')
for _c in '''LookRegistry gfx::BackendRegistry gfx::ImageRegistry
        platform::PlatformRegistry'''.split():
    SPECIAL[f'ngui::{_c}::Register'] = ('add', 'keyword register')
for _c in 'gfx::SkiaBackend gfx::Blend2DBackend platform::SdlPlatform'.split():
    SPECIAL[f'ngui::{_c}::Register'] = ('add_to_registry', 'keyword register')
for _c in 'ExportBackend PdfExportBackend SvgExportBackend'.split():
    SPECIAL[f'ngui::gfx::{_c}::Export'] = (
        'write', 'keyword export; it writes the list to a stream')
SPECIAL.update({
    'ngui::BTextView::Delete': ('erase', 'keyword delete; as std::string::erase'),
    'ngui::keys::kDelete': ('del', 'keyword delete; DEL is the ASCII name of 0x7f'),
    'ngui::AccessibleRole::Switch': ('toggle_switch', 'keyword switch'),
    'ngui::AccessibleState::Default': ('is_default', 'keyword default; the default button'),
    'ngui::ColorWellStyle::Default': ('standard', 'keyword default'),
    'ngui::BFilePanelButton::Default': ('default_button', 'keyword default'),
    'ngui::BDateFormatStyle::Long': ('long_form', 'keyword long'),
    'ngui::BDateFormatStyle::Short': ('short_form', 'keyword short'),
    'ngui::BTimeFormatStyle::Long': ('long_form', 'as DateFormatStyle'),
    'ngui::BTimeFormatStyle::Short': ('short_form', 'keyword short'),
    'ngui::BFontSpacing::Char': ('character', 'keyword char'),
    'ngui::BTypeCode::Bool': ('boolean', 'keyword bool'),
    'ngui::BTypeCode::Float': ('float32', 'keyword float; as int32'),
    'ngui::BTypeCode::Double': ('float64', 'keyword double; as int64'),
    'ngui::BLocker::Lock': (None, 'merged into lock(), which returns the bool'),
    'ngui::BLocker::Unlock': (None, 'merged into unlock()'),
    'ngui::BAlignment::Horizontal': (None, 'the public member horizontal says the same'),
    'ngui::BAlignment::Vertical': (None, 'the public member vertical says the same'),
    'ngui::gfx::LinearGradient::Stops': ('used_stops', 'the member stops holds all four'),
    'ngui::gfx::clipping_rect': ('ClippingRect', "Haiku's spelling of a type"),
    'ngui::BView::SetViewUIColor': ('set_view_color', 'an overload of set_view_color(Color) for a ColorRole (ADR-130)'),
    'ngui::BView::ViewUIColor': ('view_color_role', 'the role the view color follows'),
    'ngui::BTextView::SetTextUIColor': ('set_text_color', 'an overload for a ColorRole, as set_view_color'),
    'ngui::platform::CursorShape': ('CursorSpec', 'CursorShape is an X11 macro (ADR-129); Spec as WindowSpec beside it'),
})

TYPE_KINDS = {'CXXRecordDecl', 'EnumDecl', 'ClassTemplateDecl',
              'TypeAliasDecl', 'TypedefDecl', 'TypeAliasTemplateDecl',
              'ClassTemplatePartialSpecializationDecl', 'CXXConstructorDecl'}
METHOD_KINDS = {'CXXMethodDecl', 'FunctionDecl', 'FunctionTemplateDecl'}


def last_name(entry, old):
    """New last component of one declaration, and its flags."""
    name, kind, flags = entry['name'], entry['kind'], []
    if kind in TYPE_KINDS:
        cls = old if kind != 'CXXConstructorDecl' else entry['scope']
        if cls in RENAMED_TYPES:
            new = RENAMED_TYPES[cls]
            flags.append('renamed')
        elif name in STD_INT:
            new = STD_INT[name]
        elif re.match(r'^[a-z][a-z0-9_]*$', name):
            new = name if name in KEEP else None
        else:
            new = type_name(name)
    elif kind == 'NamespaceDecl':
        new = name
    elif kind == 'ConceptDecl':
        new = snake(name)
    elif kind in METHOD_KINDS:
        new = (name if name.startswith('operator') or name in KEEP
               else snake(name.lstrip('_')))
    elif kind in ('EnumConstantDecl', 'VarDecl'):
        new = snake(without_scope_prefix(name))
    elif kind == 'FieldDecl':
        new = snake(without_scope_prefix(name))
        if entry['access'] == 'protected':
            new += '_'
    elif kind == 'macro':
        if name in ('min_c', 'max_c') or name.endswith('_EXPORT_H'):
            new = None
        elif name.startswith('NGUI_'):
            new = 'LIB' + name
        elif name.startswith('B_'):
            new = 'LIBNGUI_' + name[2:]
        else:
            new = 'LIBNGUI_' + name
    else:
        new = name
    note = None
    if old in SPECIAL:
        new, note = SPECIAL[old]
        flags.append('special')
    if kind != 'macro' and new in KEYWORDS:
        flags.append('keyword')
    if kind not in ('macro', 'FieldDecl') and new in MACROS:
        flags.append('macro')
    return new, flags, note


def area_of(header):
    parts = PurePosixPath(header).parts
    if parts[1] == 'details':
        return 'remote'        # remote/details/hey.hpp: the remote control's parser
    if len(parts) > 2:
        return parts[1]        # libngui/gfx/X.hpp -> gfx
    return AREA.get(header)


def new_header(header):
    path = PurePosixPath(header)
    area = area_of(header)
    parts = ['libngui'] + ([area] if area else [])
    if path.parts[1] == 'details':
        parts.append('details')
    if header in EXTENSION:
        parts.append('extension')
    stem = RENAMED_HEADERS.get(path.stem, path.stem)
    return '/'.join(parts + [snake(acronyms_as_words(stem)) + '.hpp'])


def map_names(api):
    names = []
    for e in api:
        if e['access'] == 'private':
            continue
        old = f"{e['scope']}::{e['name']}" if e['scope'] else e['name']
        new, flags, note = last_name(e, old)
        names.append({'old': old, 'kind': e['kind'], 'access': e['access'],
                      'virtual': e['virtual'], 'header': e['header'],
                      'last': new, 'flags': flags, 'note': note})
    by_old = {}
    for n in names:
        by_old.setdefault(n['old'], n)
    defined = {f"{e['scope']}::{e['name']}" for e in api if e['defined']}

    def namespace_of(n):
        old = n['old']
        if old.startswith('ngui::BLayoutBuilder::internal::'):
            return 'ngui::layout::details'
        if old.startswith('ngui::BLayoutBuilder::'):
            return 'ngui::layout::builder'
        m = re.match(r'^ngui::([a-z0-9]+)::detail::', old)
        area = (m.group(1) if m
                else AREA_OF_NAME.get(old, area_of(n['header'])))
        ns = 'ngui' + (f'::{area}' if area else '')
        scope = old.rpartition('::')[0]
        # Namespaces below the area that are neither private nor the area
        # itself stay (ngui::keys).
        for part in scope.split('::')[1:]:
            if part not in (area, 'detail', 'internal', 'sdl3'):
                ns += f'::{part}'
        private = (re.search(r'::(detail|internal|sdl3)(::|$)', scope)
                   or (n['kind'] == 'CXXRecordDecl' and old not in defined))
        if private:
            ns += '::details'
            n['flags'].append('private')
        elif n['header'] in EXTENSION:
            ns += '::extension'
        return ns

    def resolve(n):
        if 'new' in n:
            return n['new']
        parent = by_old.get(n['old'].rpartition('::')[0])
        if n['last'] is None:
            n['new'] = None
        elif n['kind'] == 'NamespaceDecl':
            n['new'] = NAMESPACES.get(n['old'], n['old'])
        elif n['kind'] == 'macro' or n['last'].startswith('std::'):
            n['new'] = n['last']
        elif parent and parent['kind'] != 'NamespaceDecl':
            base = resolve(parent)
            n['new'] = f"{base}::{n['last']}" if base else None
        else:
            n['new'] = f"{namespace_of(n)}::{n['last']}"
        return n['new']

    for n in names:
        resolve(n)

    # Two old names that meet in one new name: a merge of overloads among
    # functions, a collision otherwise.
    groups, kinds = collections.defaultdict(set), collections.defaultdict(set)
    for n in names:
        if n['new'] and n['kind'] != 'CXXConstructorDecl':
            groups[n['new']].add(n['old'])
            kinds[n['new']].add(n['kind'])
    for n in names:
        others = sorted(groups.get(n['new'], set()) - {n['old']})
        if others:
            word = 'merged' if kinds[n['new']] <= METHOD_KINDS else 'collision'
            n['flags'].append(f"{word}: {', '.join(others)}")
    for n in names:
        del n['last']
    return names


# --- output -------------------------------------------------------------------


def write_json(path, headers, names):
    lines = ['{', '"headers": {']
    items = sorted(headers.items())
    lines += [f'  {json.dumps(k)}: {json.dumps(v)}'
              + (',' if i < len(items) - 1 else '')
              for i, (k, v) in enumerate(items)]
    lines += ['},', '"names": [']
    rows = sorted(names, key=lambda n: (n['header'], n['old'], n['kind']))
    lines += [f'  {json.dumps(n, sort_keys=True)}'
              + (',' if i < len(rows) - 1 else '')
              for i, n in enumerate(rows)]
    lines += [']', '}']
    path.write_text('\n'.join(lines) + '\n')


def code(text):
    return f'`{text}`' if text else '*(removed)*'


def write_markdown(path, headers, names):
    out = ['# Public names after the switch', '',
           'Generated by `.github/scripts/api-names.py` from the installed '
           'headers of the preset `skia`; do not edit. The rules are in '
           '[ADR-134](../adr/134-names-of-the-template.md); the complete table, '
           f'all {len(names)} public names, is '
           '[api-names.json](api-names.json).', '',
           '## Names to approve', '',
           'Names the rules cannot give: keyword clashes, Haiku names that '
           'read badly without Haiku, two old names that meet in one.', '',
           '| Old | New | Why |', '|---|---|---|']
    for n in sorted(names, key=lambda n: n['old']):
        if any(f in ('special', 'renamed', 'keyword', 'macro')
               or f.startswith(('merged', 'collision')) for f in n['flags']) \
                and n['kind'] != 'CXXConstructorDecl':
            why = n['note'] or ('; '.join(f for f in n['flags']
                                          if f not in ('special',)))
            out.append(f"| {code(n['old'])} | {code(n['new'])} | {why} |")
    out += ['', '## Headers', '',
            '| Old | New |', '|---|---|']
    out += [f'| `<{k}>` | `<{v}>` |' for k, v in sorted(headers.items())]
    out += ['', '## Types by namespace', '',
            'Every class, struct, enumeration and alias, without the nested '
            'ones; their members follow the rules of ADR-134.', '']
    by_ns = collections.defaultdict(list)
    for n in names:
        if n['kind'] in TYPE_KINDS - {'CXXConstructorDecl'} and n['new'] \
                and not n['new'].startswith('std::'):
            ns = n['new'].rpartition('::')[0]
            parent_is_type = any(m['new'] == ns and m['kind'] in TYPE_KINDS
                                 for m in names)
            if not parent_is_type:
                by_ns[ns].append(n)
    for ns in sorted(by_ns):
        out += [f'### `{ns}`', '', '| Old | New |', '|---|---|']
        out += [f"| `{n['old']}` | `{n['new'].rpartition('::')[2]}` |"
                for n in sorted(by_ns[ns], key=lambda n: n['new'])]
        out.append('')
    path.write_text('\n'.join(out).rstrip() + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--build', default=str(ROOT / 'build/skia'),
                        help='configured and built tree of the preset skia')
    parser.add_argument('--clang', default='clang++-20')
    parser.add_argument('--out', default=str(ROOT / 'docs/naming'))
    args = parser.parse_args()
    api, installed = read_api(Path(args.build), args.clang)
    names = map_names(api)
    headers = {h: new_header(h) for h in installed}
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    write_json(out / 'api-names.json', headers, names)
    write_markdown(out / 'api-names.md', headers, names)
    counts = collections.Counter(f.split(':')[0] for n in names
                                 for f in n['flags'])
    print(f'{len(names)} names, {len(headers)} headers:', dict(counts))


if __name__ == '__main__':
    main()
