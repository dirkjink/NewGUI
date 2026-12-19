#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Rename the names of one area after CONVENTION.md (ADR-134, step 4).

clang-tidy's readability-identifier-naming finds every declaration with its
uses on the syntax tree; this script decides the new names and writes the
replacements for clang-apply-replacements:

1. Report: run-clang-tidy with .github/scripts/rename-report.yaml over the
   compilation database of the preset skia, --export-fixes FIXES. The report
   puts the types in a style none of them has, so that each one shows up
   with its uses.
2. This script: keeps the declarations of the area's files, names each one
   from the table of names (docs/naming/api-names.json), from
   rename-overrides.json, or by the rules (prefixes f, s, g, k and Haiku's
   leading _ dropped, lower_case, _ after private and protected members),
   qualifies the uses of names that move into the area's namespace, and
   adds the uses clang-tidy leaves out (in a macro, or a name that would
   become a keyword) where the name is unambiguous. It writes OUT_DIR/
   fixes.yaml, OUT_DIR/names.tsv (every rename, for review) and OUT_DIR/
   words.tsv (for step 5).
3. Apply: clang-apply-replacements OUT_DIR.
4. rename-area.py AREA --namespaces: the namespaces of the area's files,
   changed in place: ngui -> ngui::<area>, ngui::detail and what private/
   declares -> ngui::<area>::details; forward declarations of other areas'
   types go back into namespace ngui (after step 3, which needs the old
   offsets).
5. rename-area.py AREA --text OUT_DIR: the names in comments and in the
   documents that describe the API.

usage: rename-area.py AREA FIXES OUT_DIR [--table docs/naming/api-names.json]
       rename-area.py AREA --namespaces
       rename-area.py AREA --text OUT_DIR

Code that the Linux build does not compile (_WIN32, __APPLE__, .mm) is not
in the report; it follows by hand, and CI's Windows and macOS jobs check it.
The script prints what it cannot decide (clashes, keywords, friend
declarations that need a forward declaration); the compiler finds the rest,
such as a local variable that hides a renamed method.
"""
import argparse
import collections
import json
import os
import re
import sys

ROOT = 'libngui/libngui/'
KEYWORDS = set('''alignas alignof and and_eq asm auto bitand bitor bool break case
catch char char8_t char16_t char32_t class compl concept const consteval
constexpr constinit const_cast continue co_await co_return co_yield
decltype default delete do double dynamic_cast else enum explicit export
extern false float for friend goto if inline int long mutable namespace new
noexcept not not_eq nullptr operator or or_eq private protected public
register reinterpret_cast requires return short signed sizeof static
static_assert static_cast struct switch template this thread_local throw
true try typedef typeid typename union unsigned using virtual void volatile
wchar_t while xor xor_eq'''.split())
TYPE_KINDS = ('class', 'struct', 'union', 'enum', 'type alias', 'typedef')


# --- names ------------------------------------------------------------------

def snake(name):
    name = name.replace('UInt', 'Uint').replace('RRect', 'Rrect')
    for word in ('Blend2D', 'GTest', 'LunaSvg', 'AccessKit', 'DirectWrite',
                 'LibFuzzer'):
        name = name.replace(word, word[0] + word[1:].lower())
    name = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', name)
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    return name.lower()


def acronyms_as_words(name):
    return re.sub(r'([A-Z])([A-Z]+)(?=[A-Z][a-z]|[0-9]|$)',
                  lambda m: m.group(1) + m.group(2).lower(), name)


def rule_name(old, kind, member_suffix):
    """The new name of a name that is not in the table."""
    if kind in TYPE_KINDS:
        name = old[1:] if re.match(r'^B[A-Z]', old) else old
        name = name.lstrip('_')
        return acronyms_as_words(name)
    name = old.lstrip('_') or old
    m = re.match(r'^[fsgk]([A-Z].*)$', name)
    if m:
        name = m.group(1)
    name = snake(acronyms_as_words(name)) if re.search('[A-Z]', name) else name
    if member_suffix and not name.endswith('_'):
        name += '_'
    return name


# --- a light scanner of C++ scopes -------------------------------------------

TOKEN = re.compile(r'''
    (?P<comment>//[^\n]*|/\*.*?\*/)
  | (?P<string>(?:u8|u|U|L)?R"(?P<delim>[^(\s]*)\(.*?\)(?P=delim)"
              |(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*"
              |(?:u8|u|U|L)?'(?:\\.|[^'\\\n])*')
  | (?P<pp>^[ \t]*\#(?:\\\n|[^\n])*)
  | (?P<word>[A-Za-z_]\w*)
  | (?P<punct>::|[{};()<>=,:])
''', re.S | re.M | re.X)


class Scopes:
    """For each offset of a file: the scopes around it, outermost first, as
    ('namespace', 'a::b') or ('class', 'Name') or ('block', '')."""

    def __init__(self, text):
        self.events = []    # (offset, push|pop, scope)
        stack = []
        pending = []        # words since the last ; { }
        for m in TOKEN.finditer(text):
            if m.group('word'):
                pending.append(m.group('word'))
                continue
            p = m.group('punct')
            if not p:
                continue
            if p == '{':
                scope = self._scope(pending)
                stack.append(scope)
                self.events.append((m.end(), 'push', scope))
                pending = []
            elif p == '}':
                if stack:
                    self.events.append((m.start(), 'pop', stack.pop()))
                pending = []
            elif p == ';':
                pending = []
            else:
                pending.append(p)

    @staticmethod
    def _scope(words):
        if 'namespace' in words:
            i = words.index('namespace')
            name = ''.join(w for w in words[i + 1:] if w not in ('inline',))
            return ('namespace', name)
        # class Foo final : public Bar {  /  enum class E : int {
        for kw in ('class', 'struct', 'union', 'enum'):
            if kw in words:
                i = words.index(kw)
                rest = [w for w in words[i + 1:]
                        if w not in ('class', 'struct') and not w.startswith('NGUI_')
                        and w not in ('alignas', '[', ']')]
                if words and words[0] == 'template' or '(' not in words[:i]:
                    if rest and re.match(r'^[A-Za-z_]\w*$', rest[0]):
                        # Name or Outer::Name
                        name = rest[0]
                        j = 1
                        while j + 1 < len(rest) and rest[j] == '::':
                            name += '::' + rest[j + 1]
                            j += 2
                        return ('class', name)
        return ('block', '')

    def at(self, offset):
        if not hasattr(self, 'states'):
            self.positions, self.states = [0], [()]
            stack = []
            for pos, what, scope in self.events:
                if what == 'push':
                    stack.append(scope)
                elif stack:
                    stack.pop()
                self.positions.append(pos)
                self.states.append(tuple(stack))
        import bisect
        return list(self.states[bisect.bisect_right(self.positions, offset) - 1])


def qualified(scopes, name):
    parts = []
    for kind, n in scopes:
        if kind in ('namespace', 'class') and n:
            parts.append(n)
        elif kind == 'block':
            return None     # a local name
    return '::'.join(parts + [name])


def namespace_of(scopes):
    return '::'.join(n for k, n in scopes if k == 'namespace' and n)


# --- the area ----------------------------------------------------------------

# core is renamed in parts (ADR-134): RENAME_CORE_PART=view,window ... takes the
# core files of these stems (view.cpp, view.hpp, private/view_text.hpp needs
# view_text), RENAME_CORE_PART=-view,window ... all core files but those.
CORE_PART = os.environ.get('RENAME_CORE_PART', '')


def core_part(rel):
    if not CORE_PART:
        return True
    stem = os.path.basename(rel).split('.')[0]
    exclude = CORE_PART.startswith('-')
    return (stem in CORE_PART.lstrip('-').split(',')) != exclude


def area_files(area):
    if area == 'rest':
        # the code of no area: tests, test support and the programs
        return lambda rel: rel.startswith('@')
    if area == 'core':
        return lambda rel: ('/' not in rel or rel.startswith('private/') and rel.count('/') == 1) \
            and core_part(rel)
    return lambda rel: rel.startswith(area + '/')


def is_private(rel):
    """Whether the file holds what only its area uses: a header in private/,
    or the source file of one (layout/layouter.cpp of
    layout/private/layouter.hpp)."""
    if rel.startswith('private/') or '/private/' in rel:
        return True
    folder, name = os.path.split(rel)
    stem, ext = os.path.splitext(name)
    return ext == '.cpp' and not os.path.exists(ROOT + os.path.join(folder, stem + '.hpp')) \
        and os.path.exists(ROOT + os.path.join(folder, 'private', stem + '.hpp'))


# Directories of an implementation that had a namespace of their own.
IMPLEMENTATIONS = {'platform': ('sdl3',)}


def moved_namespace(ns, area, rel=''):
    """The namespace of the area's code after the switch: ngui ->
    ngui::<area>, ngui::detail -> ngui::<area>::details; what an area's
    private/ declares is in its details (the template's rule CODE-16), what
    its extension/ declares in its extension. rel is the file."""
    parts = ns.split('::') if ns else []
    if not parts or parts[0] != 'ngui' or area == 'rest':
        return ns
    rest = parts[1:]
    if rest[:1] == ['compat'] and area != 'compat':
        return ns           # the ported looks keep Haiku's names (ADR-134)
    if rest[:1] and rest[0] != area and os.path.isdir(ROOT + rest[0]):
        return ns           # another area's
    if area != 'core' and rest[:1] == [area]:
        rest = rest[1:]
    if area == 'layout' and rest[:1] == ['BLayoutBuilder']:
        rest = rest[1:] if rest[1:2] == ['internal'] else ['builder'] + rest[1:]
    part = 'details' if is_private(rel) else 'extension' if '/extension/' in rel else None
    if rest[:1] and rest[0] in ('detail', 'internal', 'details') + IMPLEMENTATIONS.get(area, ()):
        part = 'details'
        rest = rest[1:]
    head = ['ngui'] + ([area] if area != 'core' else []) + ([part] if part else [])
    return '::'.join(head + rest)


def keep_foreign_namespaces(text, area):
    """namespace ngui { namespace text { class TextSystem; } }: a forward
    declaration of another area's type stays in that area's namespace."""
    return re.sub(
        r'^namespace ngui::' + area + r' \{\n+namespace (\w+) \{\n((?:(?:class|struct) \w+;\n)+)\}[^\n]*\n+'
        r'\}  // namespace ngui::' + area + '\n',
        r'namespace ngui::\1 {\n\2}  // namespace ngui::\1\n', text, flags=re.M)


HEAD = re.compile(r'^namespace (ngui::\w+(?:::details)?) \{\n((?:\n|(?:class|struct|union) \w+;\n)*)', re.M)


def hoist_forward_declarations(text, own_types, area):
    """Forward declarations of types outside the area, at the head of a
    namespace block that moved into the area's namespace, go back in front
    of the block, into namespace ngui."""
    def block(m):
        ns, head = m.group(1), m.group(2)
        if ns not in (f'ngui::{area}', f'ngui::{area}::details'):
            return m.group(0)
        names = re.findall(r'^(?:class|struct|union) (\w+);$', head, re.M)
        foreign = [n for n in names if n not in own_types]
        if not foreign:
            return m.group(0)
        hoisted = ''.join(f'{d}\n' for d in re.findall(r'^.*;$', head, re.M)
                          if re.match(r'(?:class|struct|union) (\w+);', d).group(1) in foreign)
        kept = ''.join(f'{d}\n' for d in re.findall(r'^.*;$', head, re.M)
                       if re.match(r'(?:class|struct|union) (\w+);', d).group(1) not in foreign)
        return (f'namespace ngui {{\n{hoisted}}}  // namespace ngui\n\n'
                f'namespace {ns} {{\n\n' + (kept + '\n' if kept else ''))
    return HEAD.sub(block, text)


def rename_namespaces(area):
    """Step 4: the namespace blocks of the area's files."""
    in_area = area_files(area)
    own_types = set()
    for dirpath, _, names in os.walk(ROOT):
        for name in names:
            rel = os.path.join(dirpath, name)[len(ROOT):]
            if name.endswith(('.hpp', '.cpp', '.mm')) and in_area(rel):
                own_types |= set(re.findall(
                    r'\b(?:class|struct|union|enum(?:\s+class)?)\s+(?:NGUI_\w+\s+)?'
                    r'(\w+)\b[^;{()]*\{', open(os.path.join(dirpath, name),
                                                encoding='utf-8').read()))
    changed = 0
    for dirpath, _, names in os.walk(ROOT):
        for name in names:
            path = os.path.join(dirpath, name)
            rel = path[len(ROOT):]
            if not name.endswith(('.hpp', '.cpp', '.mm')) or not in_area(rel) \
                    or rel.startswith('compat/'):
                continue
            t = open(path, encoding='utf-8').read()

            def ns(m):
                return m.group(1) + moved_namespace(m.group(2), area, rel)

            n = re.sub(r'(\bnamespace\s+)(ngui(?:::\w+)*)(?=\s*\{)', ns, t)
            n = re.sub(r'(//\s*namespace\s+)(ngui(?:::\w+)*)\b', ns, n)
            n = re.sub(r'(\bnamespace\s+)(?:detail|internal)(?=\s*\{)', r'\1details', n)
            n = re.sub(r'(//\s*namespace\s+)(?:detail|internal)\b', r'\1details', n)
            n = keep_foreign_namespaces(n, area) if area != 'core' else n
            n = hoist_forward_declarations(n, own_types, area) if area != 'core' else n
            if n != t:
                open(path, 'w', encoding='utf-8').write(n)
                changed += 1
    print(f'{changed} files', file=sys.stderr)


DOCS = ('README.md', 'docs/feature-overview.md', 'libngui/data/icons/haiku/README.md',
        'docs/canvas-core-profile-specification.md')


def rename_in_text(out):
    """Step 5: the renamed names in comments and in the documents that
    describe the API (not in ADRs and assessments, which record history). A
    name with one hump (Print) only where a call follows: Print()."""
    pairs = [l.rstrip('\n').split('\t') for l in open(os.path.join(out, 'words.tsv'))]
    qualified_ = {o: n for o, n in pairs if '::' in o}
    # the same with the class's new name, where comments already have it
    qualified_.update({n.split('::')[0] + '::' + o.split('::')[1]: n
                       for o, n in list(qualified_.items())})
    pairs = [(o, n) for o, n in pairs if '::' not in o]
    distinct = {o: n for o, n in pairs if re.search(r'[A-Z].*[A-Z]|^[a-z_]+[A-Z]|^_', o)}
    callable_ = {o: n for o, n in pairs if o not in distinct}
    # Haiku's BPrintJob stays Haiku's.
    word = re.compile(r'(?<!Haiku\'s `)(?<!Haiku\'s )(?<![\w.-])(' + '|'.join(map(re.escape, sorted(distinct, key=len, reverse=True)))
                      + r')\b') if distinct else None
    call = re.compile(r'(?<![\w.-])(' + '|'.join(map(re.escape, callable_)) + r')(?=\(\))') \
        if callable_ else None

    qual = re.compile(r'(?<!Haiku\'s )(?<![\w:])(' + '|'.join(map(re.escape, qualified_)) + r')\b') \
        if qualified_ else None

    # One pass, so that a new name is not taken for an old one
    # (BColorScheme::Dark -> ColorScheme::dark, whose ColorScheme is also
    # the old name of a method); Haiku's BLooper::Quit() stays Haiku's.
    parts = [(r, table) for r, table in ((qual, qualified_), (word, distinct), (call, callable_)) if r]
    both = re.compile('|'.join(f'(?P<p{i}>{r.pattern})' for i, (r, _) in enumerate(parts)))

    def sub(t):
        def one(m):
            for i, (_, table) in enumerate(parts):
                if m.group(f'p{i}') is not None:
                    if re.search(r"Haiku's `?\w+::$", t[max(0, m.start() - 60):m.start()]):
                        return m.group(0)
                    return table[m.group(0)]
            return m.group(0)
        return both.sub(one, t)

    changed = 0
    files = list(DOCS)
    for top in ['libngui'] + sorted(d for d in os.listdir('.') if d.startswith('ngui_')):
        for dirpath, _, names in os.walk(top):
            files += [os.path.join(dirpath, n) for n in names
                      if n.endswith(('.hpp', '.cpp', '.mm', '.h'))]
    for path in files:
        if not os.path.exists(path) or '/compat/' in path:
            continue
        t = open(path, encoding='utf-8').read()
        if '\nnamespace ngui::compat {' in t:
            continue        # a ported look: its comments name Haiku's functions
        if path.endswith('.md'):
            n = sub(t)
        else:
            n = TOKEN.sub(lambda m: sub(m.group(0)) if m.group('comment') else m.group(0), t)
        if n != t:
            open(path, 'w', encoding='utf-8').write(n)
            changed += 1
    print(f'{changed} files', file=sys.stderr)


def main():
    if '--text' in sys.argv:
        rename_in_text(sys.argv[3])
        return
    if '--namespaces' in sys.argv:
        rename_namespaces(sys.argv[1])
        return
    ap = argparse.ArgumentParser()
    ap.add_argument('area', help='an area below libngui/libngui/, core, or rest (the code of no area)')
    ap.add_argument('fixes')
    ap.add_argument('out')
    ap.add_argument('--table', default='docs/naming/api-names.json')
    ap.add_argument('--overrides', default='.github/scripts/rename-overrides.json')
    args = ap.parse_args()
    # Names the rules would make clash (RenderPage and _RenderPage), by the
    # old qualified name.
    overrides = json.load(open(args.overrides)) if os.path.exists(args.overrides) else {}
    top = os.getcwd() + '/'
    in_area = area_files(args.area)

    def area_path(path):
        """What in_area takes: the path below ROOT, or '@' and the path in
        the checkout for code outside the library (area rest)."""
        if path.startswith(top + ROOT):
            return path[len(top + ROOT):]
        if path.startswith(top) and not re.search(r'/(?:build|vcpkg[^/]*)/', path[len(top) - 1:]):
            return '@' + path[len(top):]
        return None

    table = json.load(open(args.table))
    by_old = {}
    for n in table['names']:
        by_old.setdefault(n['old'], []).append(n)

    import yaml
    loader = getattr(yaml, 'CSafeLoader', yaml.SafeLoader)
    cache = args.fixes + '.pickle'      # the report is large; parse it once
    if os.path.exists(cache) and os.path.getmtime(cache) > os.path.getmtime(args.fixes):
        import pickle
        fixes = pickle.load(open(cache, 'rb'))
    else:
        import pickle
        fixes = yaml.load(open(args.fixes), Loader=loader)['Diagnostics']
        pickle.dump(fixes, open(cache, 'wb'))

    # clang-tidy gives byte offsets: the files are read as latin-1, one
    # character per byte (the names themselves are ASCII).
    texts = {}

    def text(path):
        if path not in texts:
            texts[path] = open(path, encoding='latin-1').read()
        return texts[path]

    scanners = {}

    def scopes(path, offset):
        if path not in scanners:
            scanners[path] = Scopes(text(path))
        return scanners[path].at(offset)

    # One entry per entity. A type or a name declared in a header is one
    # entity wherever clang-tidy reported it (a translation unit reports the
    # declaration it sees first, a forward declaration in another header
    # included); a name of a source file is one per place.
    msg = re.compile(r"invalid case style for (.+?) '([^']+)'")
    entities = {}
    ported = {}     # name in ngui::compat (kept as Haiku's) -> whether it is a type
    for d in fixes:
        m = d['DiagnosticMessage']
        path = m['FilePath']
        if not path.startswith(top + ROOT) and not (args.area == 'rest' and area_path(path)):
            continue
        mm = msg.match(m['Message'])
        if not mm:
            continue
        kind, old = mm.group(1), mm.group(2)
        if kind == 'namespace':
            continue        # --namespaces moves the blocks, a type its qualifier
        if old == 'PrintTo':
            continue        # GoogleTest finds the printer of a type by this name
        is_type = kind.split()[-1] in ('class', 'struct', 'union', 'enum', 'typedef') \
            or kind.endswith('type alias')
        sc = scopes(path, m['FileOffset'])
        if path[len(top + ROOT):].startswith('compat/') \
                or namespace_of(sc).startswith('ngui::compat'):
            ported[old] = ported.get(old, False) or is_type
            continue
        qual = qualified(sc, old)
        friend = is_type and re.search(r'\bfriend\s+(?:class|struct)\s+$',
                                       text(path)[max(0, m['FileOffset'] - 30):m['FileOffset']])
        if friend:
            # names the type of the namespace, not one of the class
            qual = namespace_of(sc) + '::' + old
        if qual and (is_type or path.endswith('.hpp')):
            key = ('entity', kind, qual)
        else:
            key = ('place', path, m['FileOffset'])
        e = entities.setdefault(key, {'kind': kind, 'old': old, 'qual': qual,
                                      'type': is_type, 'decls': set(),
                                      'suffix': False, 'reps': set()})
        if not friend:
            e['decls'].add((path, m['FileOffset'], namespace_of(sc)))
        e['reps'].add((path, m['FileOffset'], len(old)))
        if not m['Replacements']:
            e['unfixed'] = True
        for r in m['Replacements']:
            e['reps'].add((r['FilePath'], r['Offset'], r['Length']))
            if str(r['ReplacementText']).endswith('_') and not old.endswith('_'):
                e['suffix'] = True

    def is_definition(path, offset):
        after = text(path)[offset:offset + 300]
        semi, brace = after.find(';'), after.find('{')
        return brace != -1 and (semi == -1 or brace < semi)

    definitions = {}

    def find_definition(name):
        """The file that defines type name (clang-tidy reports a type at the
        first declaration a translation unit sees, often a forward one)."""
        if not definitions:
            pat = re.compile(r'\b(?:class|struct|union|enum(?:\s+class)?)\s+'
                             r'(?:NGUI_\w+\s+)?([A-Za-z_]\w*)\b[^;{()]*\{')
            for dirpath, _, names in os.walk(ROOT):
                for n in names:
                    if n.endswith(('.hpp', '.cpp', '.mm')):
                        f = top + os.path.join(dirpath, n)
                        for m in pat.finditer(text(f)):
                            definitions.setdefault(m.group(1), set()).add(
                                (f, m.start(1)))
        return sorted(definitions.get(name, ()))

    def home(e):
        """The declaration that decides the area: the table's header, else a
        definition, else any. Returns (path, offset, namespace)."""
        decls = sorted(e['decls'])
        rows = by_old.get(e['qual'] or '', [])
        if rows:
            header = top + ROOT + table['headers'][rows[0]['header']][len('libngui/'):]
            for d in decls:
                if d[0] == header:
                    return d
            return (header, -1, decls[0][2] if decls else e['qual'].rsplit('::', 1)[0])
        for d in decls:
            if is_definition(d[0], d[1]):
                return d
        if e['type']:
            for f, off in find_definition(e['old']):
                if namespace_of(scopes(f, off)) == decls[0][2]:
                    return (f, off, decls[0][2])
        return decls[0]

    problems = []
    renames = []
    quals = []
    clash = {}
    for key, e in sorted(entities.items(), key=lambda kv: str(kv[0])):
        if not e['decls']:
            # reported at a friend declaration only
            outer = e['qual'].rsplit('::', 1)[0]
            e['decls'] |= {(f, off, outer) for f, off in find_definition(e['old'])
                           if namespace_of(scopes(f, off)) == outer}
            if not e['decls'] and e['qual'] not in by_old:
                problems.append(f"friend {e['qual']}: no declaration found")
                continue
        path, offset, ns = home(e)
        if not in_area(area_path(path) or ''):
            continue
        kind, old, qual = e['kind'], e['old'], e['qual']
        rows = by_old.get(qual or '', [])
        if qual in overrides:
            entry = None
            new = overrides[qual]
        elif rows:
            news = {r['new'] for r in rows}
            if len(news) > 1:
                problems.append(f'{path}:{offset}: {qual} has {sorted(news)}')
                continue
            entry = news.pop()
            if entry is None:
                # merged or removed by the table: --overrides or a hand edit
                problems.append(f'{qual}: no new name in the table (an entry in --overrides decides)')
                continue
            new = entry.rsplit('::', 1)[1]
        else:
            entry = None
            new = rule_name(old, 'class' if e['type'] else kind, e['suffix'])
        if qual:
            clash.setdefault((qual.rsplit('::', 1)[0], new), set()).add(qual)
        # Names at namespace scope move with their namespace; members,
        # parameters and locals stay where they are.
        movable = e['type'] or not re.search(r'parameter|member|method|local', kind)
        at_ns = movable and qual is not None and ns and qual == ns + '::' + old
        if at_ns:
            target = entry.rsplit('::', 1)[0] if entry else moved_namespace(
                ns, args.area, path[len(top + ROOT):])
        else:
            target = ns
        if new in KEYWORDS:
            problems.append(f'{path}:{offset}: {qual or old} -> {new} is a keyword')
            continue
        if new == old and target == ns:
            continue
        decl_places = {(path, offset)}
        renames.append((decl_places, kind, old, new, ns, target, e['reps'], at_ns))
        quals.append(qual)

    for (scope, new), olds in sorted(clash.items()):
        if len(olds) > 1:
            problems.append(f'{scope}: {sorted(olds)} would all be {new} '
                            f'(an entry in --overrides decides)')

    # Uses clang-tidy does not fix: in a macro (it then fixes none in that
    # translation unit) or in code the Linux build does not compile. A name
    # that only one entity has is replaced as a word in the code, outside
    # comments and strings: in the area's files and in those that include
    # one of its headers; a type in every source file, where no call or
    # member access shows another entity of the name. A name more entities
    # share is replaced where its class qualifies it (PrintService::Default,
    # which clang-tidy leaves for the keyword).
    owners = collections.Counter()
    type_owners = collections.Counter()
    for e in entities.values():
        owners[e['old']] += 1
        type_owners[e['old']] += e['type']
    for name, is_type in ported.items():
        owners[name] += 1
        type_owners[name] += is_type
    uses_area = re.compile(r'^\s*#\s*include\s*[<"](?:libngui/)?' + (
        re.escape(args.area) + '/' if args.area != 'core' else ''), re.M)
    words = {}      # word -> [(file, offset, whether the file uses the area)]
    for dirpath, _, names in os.walk('.'):
        if '/build' in dirpath or '/.git' in dirpath or '/vcpkg' in dirpath:
            continue
        for n in names:
            if n.endswith(('.hpp', '.cpp', '.mm', '.h', '.inc')):
                f = top + os.path.normpath(os.path.join(dirpath, n))
                rel = area_path(f)
                near = bool(rel is not None and in_area(rel) or uses_area.search(text(f)))
                for m in TOKEN.finditer(text(f)):
                    if m.group('word'):
                        words.setdefault(m.group('word'), []).append((f, m.start(), near))
                    elif m.group('pp'):
                        for w in re.finditer(r'[A-Za-z_]\w*', m.group('pp')):
                            words.setdefault(w.group(0), []).append(
                                (f, m.start() + w.start(), near))

    def private_to(decl, f):
        """Whether a name is declared in a source file other than f (a test's
        fDriver is not the fDriver of the next test)."""
        return all(p.endswith(('.cpp', '.mm')) and p != f for p, _ in decl)

    added = collections.Counter()
    for i, (decl, kind, old, new, ns, target, reps, ns_scope) in enumerate(renames):
        qual = quals[i]
        owner = qual.rsplit('::', 2)[-2] if qual and qual.count('::') >= 2 else None
        is_type = kind.split()[-1] in TYPE_KINDS or kind.endswith('type alias')
        covered = {(p, o) for p, o, _ in reps}
        for f, off, near in words.get(old, ()):
            if (f, off) in covered:
                continue
            t = text(f)
            if re.search(r'\b(?:class|struct|enum|typename)\s+' + re.escape(old) + r'\s*[>,{:]', t) \
                    and not any(p == f for p, _ in decl):
                continue        # the file's own type or template parameter
            if ns == 'ngui::BLayoutBuilder' and is_type:
                continue        # Group, Menu ...: only with their qualifier
            if owners[old] == 1 and near and not private_to(decl, f) \
                    and not (kind == 'enum constant' and '_' not in old):
                pass
            elif is_type and type_owners[old] == 1 and not private_to(decl, f) \
                    and not re.search(
                    r'(?:\.|->)\s*$', t[max(0, off - 20):off]) and not re.match(
                    r'\s*\(', t[off + len(old):off + len(old) + 20]):
                pass
            elif ported.get(owner) and f.startswith(top + ROOT + 'compat/'):
                continue        # compat::BFont, not ngui::BFont
            elif not (owner and re.match('[A-Z]', owner) and re.search(
                    r'\b' + re.escape(owner) + r'\s*::\s*$', t[max(0, off - 100):off])):
                continue
            reps.add((f, off, len(old)))
            added[f[len(top):]] += 1
    for f, n in sorted(added.items()):
        print(f'by word: {f}: {n}', file=sys.stderr)

    out = []
    for decl, kind, old, new, ns, target, reps, ns_scope in renames:
        for (path, off, length) in sorted(reps):
            t = text(path)
            if t[off:off + length] != old:
                problems.append(f'{path}:{off}: expected {old}, found {t[off:off + length]!r}')
                continue
            start, end, repl = off, off + length, new
            if ns_scope and target != ns:
                rel = area_path(path)
                here = None
                if rel is not None and in_area(rel):
                    here = moved_namespace(namespace_of(scopes(path, off)), args.area, rel)
                start, end, repl = qualify(t, off, length, old, new, ns, target,
                                           here, (path, off) in decl)
            out.append({'FilePath': path, 'Offset': start, 'Length': end - start,
                        'ReplacementText': repl})

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, 'fixes.yaml'), 'w') as f:
        yaml.safe_dump({'MainSourceFile': '', 'Replacements': out}, f,
                       sort_keys=False)
    summary = collections.Counter(k for _, k, *_ in renames)
    print(f'{len(renames)} names, {len(out)} replacements: {dict(summary)}',
          file=sys.stderr)
    with open(os.path.join(args.out, 'words.tsv'), 'w') as f:
        types = {q.rsplit('::', 1)[1]: n for q, (_, _, o, n, *_) in zip(quals, renames)
                 if q and q.endswith('::' + o) and re.match('[A-Z]', n)}
        for qual, (decl, kind, old, new, ns, target, reps, ns_scope) in zip(quals, renames):
            if owners[old] == 1 and new != old:
                f.write(f'{old}\t{new}\n')
            if qual and qual.count('::') >= 2 and new != old:
                # PrintService::Default -> PrintService::get_default
                owner = qual.rsplit('::', 2)[-2]
                f.write(f'{owner}::{old}\t{types.get(owner, owner)}::{new}\n')
    with open(os.path.join(args.out, 'names.tsv'), 'w') as f:
        for decl, kind, old, new, ns, target, reps, ns_scope in renames:
            f.write(f'{kind}\t{ns}\t{old}\t{target}\t{new}\n')
    for friend in sorted(set(FRIENDS)):
        problems.append(f'friend {friend}: needs a forward declaration in front')
    for p in problems:
        print(p, file=sys.stderr)


def relative(target):
    """ngui::print::details -> print::details (as written inside ngui)."""
    return target.split('::', 1)[1] if '::' in target else ''


QUALIFIER = re.compile(r'((?:::)?(?:[A-Za-z_]\w*\s*::\s*)+)$')
FORWARD = re.compile(r'(?:^|[;{}\n])\s*((?:friend\s+)?(?:class|struct|union|enum(?:\s+class|\s+struct)?)\s+(?:NGUI_\w+\s+)?)$')


FRIENDS = []


def qualify(t, off, length, old, new, ns, target, here, is_decl):
    """The replacement of one use of a name that moves from namespace ns to
    target: (start, end, text). here is the namespace the use stands in
    after the move if it is in the area's files, else None."""
    end = off + length
    before = t[max(0, off - 200):off]
    q = QUALIFIER.search(before)
    if q:
        qual = re.sub(r'\s+', '', q.group(1))
        names = [p for p in qual.split('::') if p]
        ns_parts = ns.split('::')
        # A namespace qualifier (ngui::, ngui::detail::, detail::): written
        # anew; a class qualifier (Foo::Foo) stays.
        if names and names == ns_parts[-len(names):]:
            start = off - len(q.group(1))
            lead = '::' if qual.startswith('::') else ''
            if names[0] == 'ngui':
                return start, end, f'{lead}{target}::{new}'
            if here is not None and target.startswith(here + '::'):
                return start, end, f'{target[len(here) + 2:]}::{new}'
            return start, end, f'{relative(target)}::{new}'
        return off, end, new
    if is_decl:
        return off, end, new
    if here is not None:
        if here == target:
            return off, end, new
        if target.startswith(here + '::'):
            return off, end, target[len(here) + 2:] + '::' + new
        return off, end, f'{relative(target)}::{new}'
    if re.search(r'\bfriend\s+(?:class|struct)\s+$', before):
        FRIENDS.append(f'{relative(target)}::{new}')
    f = FORWARD.search(before)
    after = t[end:end + 40]
    if f and re.match(r'\s*(?::[^;{]*)?;', after) and not f.group(1).startswith('friend'):
        start = off - len(f.group(1))
        semi = end + after.index(';') + 1
        decl = f.group(1) + new + t[end:semi]
        return start, semi, f'namespace {relative(target)} {{ {decl} }}'
    return off, end, f'{relative(target)}::{new}'


if __name__ == '__main__':
    main()
