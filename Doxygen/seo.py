#!/usr/bin/env python3
"""Make the Doxygen pages clean for search engines (Google Search Console: "duplicate without user-selected canonical").

    seo.py [HTML_FOLDER [ZIP_FILE]]     default: output/html and output/doxygen.zip next to this file

Every page gets <link rel="canonical"> with its address on the site.
The pages made by Doxygen that only list or repeat other pages (sources, indexes, folders...) also get
<meta name="robots" content="noindex, follow">: search engines follow their links but do not show them.
Running it again changes nothing.
Then the content of the folder is put in a zip archive, ready to be copied in /doxygen/ on the site.
"""
import fnmatch
import os
import sys
import zipfile

SITE_URL = 'https://www.jo-engine.org/doxygen/'
HOME_PAGE = 'index.html'
NOINDEX_PATTERNS = (
    '*_source.html',
    'functions*.html',
    'globals*.html',
    'dir_*.html',
    '*_8md.html',
    'files.html',
    'annotated.html',
    'classes.html',
    'pages.html',
    'todo.html',
    'bug.html',
    'deprecated.html',
    'doxygen_crawl.html',
)
CANONICAL_MARK = 'rel="canonical"'
ROBOTS_MARK = 'name="robots"'
HEAD_END = '</head>'
ENCODING = 'utf-8'

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_FOLDER = os.path.join(HERE, 'output', 'html')
DEFAULT_ZIP = os.path.join(HERE, 'output', 'doxygen.zip')


def page_url(name):
    return SITE_URL if name == HOME_PAGE else SITE_URL + name


def is_noindex(name):
    return any(fnmatch.fnmatch(name, pattern) for pattern in NOINDEX_PATTERNS)


def fix_page(path, name):
    with open(path, encoding=ENCODING, errors='surrogateescape') as f:
        html = f.read()
    if HEAD_END not in html:
        return None
    tags = []
    if CANONICAL_MARK not in html:
        tags.append('<link rel="canonical" href="%s"/>' % page_url(name))
    noindex = is_noindex(name)
    if noindex and ROBOTS_MARK not in html:
        tags.append('<meta name="robots" content="noindex, follow"/>')
    if tags:
        html = html.replace(HEAD_END, '\n'.join(tags) + '\n' + HEAD_END, 1)
        with open(path, 'w', encoding=ENCODING, errors='surrogateescape', newline='') as f:
            f.write(html)
    return noindex, bool(tags)


def make_zip(folder, zip_path):
    count = 0
    with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as archive:
        for root, _, files in os.walk(folder):
            for name in sorted(files):
                path = os.path.join(root, name)
                archive.write(path, os.path.relpath(path, folder).replace(os.sep, '/'))
                count += 1
    return count


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_FOLDER
    zip_path = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_ZIP
    if not os.path.isdir(folder):
        print('Folder not found: %s' % folder)
        print('Generate the documentation first (doxygen Doxyfile).')
        return 1
    indexed = hidden = changed = skipped = 0
    for name in sorted(os.listdir(folder)):
        if not name.endswith('.html'):
            continue
        result = fix_page(os.path.join(folder, name), name)
        if result is None:
            skipped += 1
            continue
        noindex, was_changed = result
        hidden += noindex
        indexed += not noindex
        changed += was_changed
    print('Doxygen pages for search engines, in %s' % folder)
    print('  %d pages shown by search engines (canonical address)' % indexed)
    print('  %d pages hidden from results, their links still followed (noindex, follow)' % hidden)
    print('  %d pages changed now, %d already done' % (changed, indexed + hidden - changed))
    if skipped:
        print('  %d pages without <head> left as they are' % skipped)
    count = make_zip(folder, zip_path)
    print('Archive: %s (%d files, %d KB)' % (zip_path, count, os.path.getsize(zip_path) // 1024))
    return 0


if __name__ == '__main__':
    sys.exit(main())
