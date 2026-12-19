import json
import os
import pathlib
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[2]
API = 'https://api.github.com/repos/metawka/exDesktop/releases?per_page=20'


def fetch():
    request = urllib.request.Request(API, headers={
        'Accept': 'application/vnd.github+json',
        'User-Agent': 'exDesktop-latest',
        'Authorization': 'Bearer ' + os.environ['GH_TOKEN'],
    })
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def slim(release):
    return {
        'tag_name': release['tag_name'],
        'name': release.get('name') or release['tag_name'],
        'body': release.get('body') or '',
        'published_at': release.get('published_at'),
        'prerelease': bool(release.get('prerelease')),
        'draft': False,
        'html_url': release.get('html_url'),
        'assets': [{
            'name': asset['name'],
            'size': asset.get('size', 0),
            'browser_download_url': asset['browser_download_url'],
            'digest': asset.get('digest') or '',
        } for asset in release.get('assets', [])],
    }


def write(name, release):
    path = ROOT / name
    text = json.dumps(slim(release), ensure_ascii=False, indent=2) + '\n'
    if not path.exists() or path.read_text(encoding='utf-8') != text:
        path.write_text(text, encoding='utf-8', newline='\n')
        print('updated', name, release['tag_name'])


def main():
    releases = [r for r in fetch() if not r.get('draft')]
    stable = next((r for r in releases if not r.get('prerelease')), None)
    if stable:
        write('latest.json', stable)
    if releases:
        write('latest-beta.json', releases[0])


if __name__ == '__main__':
    main()
