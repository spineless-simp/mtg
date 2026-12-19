"""Cache the full public Starter Commander lineup before any deals."""
import json
import time
import hashlib
import sys
import urllib.request
from pathlib import Path
from faces import save, fetch

ROOT = Path.home()/'.cache/hearth/scd'
DECKS = ('DraconicDestruction', 'FirstFlight', 'GraveDanger', 'TokenTriumph')
EXTRA_DECKS = (
    ('ChaosIncarnate', 'ChaosIncarnate_SCD'),
    ('ElvenEmpire', 'ElvenEmpire_KHC'),
    ('PhantomPremonition', 'PhantomPremonition_KHC'),
    ('PrismariPerformance', 'PrismariPerformance_C21'),
    ('QuantumQuandrix', 'QuantumQuandrix_C21'),
    ('WitherbloomWitchcraft', 'WitherbloomWitchcraft_C21'),
    ('LoreholdLegacies', 'LoreholdLegacies_C21'),
    ('CovenCounters', 'CovenCounters_MIC'),
)
HEADERS = {'User-Agent': 'Hearth/0.2 (+https://github.com/spineless-simp/mtg)', 'Accept': 'application/json'}

def cache(decks_only=False):
    ROOT.mkdir(parents=True, exist_ok=True)
    cards, lists, sources = {}, [], []
    for name in DECKS:
        url = f'https://mtgjson.com/api/v5/decks/{name}_SCD.json'
        path = ROOT/(name+'.json')
        if not path.exists():
            req = urllib.request.Request(url, headers=HEADERS)
            with urllib.request.urlopen(req, timeout=25) as response:
                save(path, response.read())
        data = json.loads(path.read_bytes())['data']
        sources.append(dict(url=url, path=path.name, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        deck = []
        for zone, expected in [('commander', 1), ('mainBoard', 99)]:
            if sum(c['count'] for c in data[zone]) != expected:
                raise ValueError(name)
            for c in data[zone]:
                if c['setCode'] != 'SCD' or not 1 <= c['count'] <= 99:
                    raise ValueError(name)
                cards.setdefault(c['name'], c)
                deck.extend([c['name']] * c['count'])
        lists.extend(deck)
    save(ROOT/'decks.txt', ('\n'.join(lists)+'\n').encode())
    names = {n:i for i,n in enumerate(cards,1)}
    save(ROOT/'names.json',json.dumps(names).encode())
    for stem, file_name in EXTRA_DECKS:
        path = ROOT/(stem+'.json')
        if not path.exists():
            url = f'https://mtgjson.com/api/v5/decks/{file_name}.json'
            try:
                req = urllib.request.Request(url, headers=HEADERS)
                with urllib.request.urlopen(req, timeout=25) as response:
                    save(path, response.read())
            except OSError as error:
                print('Extra deck skipped:', stem, error, flush=True)
    if decks_only:
        print('Starter Commander decks cached:', len(lists), 'cards,', len(cards), 'unique names,', len(EXTRA_DECKS), 'extra decks')
        return
    assets = []
    for name,c in cards.items():
        uid = c['identifiers']['scryfallId']
        url = f'https://cards.scryfall.io/normal/front/{uid[0]}/{uid[1]}/{uid}.jpg'
        path = ROOT/f'{names[name]}.jpg'
        assets.append(dict(id=uid,name=name,url=url,path=path.name,artist=c['artist'],
                           attribution='Wizards of the Coast and credited artist',
                           terms='https://company.wizards.com/en/legal/fancontentpolicy',
                           modifications=None,redistribute=False))
        if not path.exists():
            for attempt in range(3):
                try:
                    time.sleep(.12)
                    image = fetch(url)
                    if not image.startswith(b'\xff\xd8'): raise ValueError(name)
                    save(path,image)
                    break
                except (ValueError,OSError) as error:
                    if attempt == 2: print(name,error,flush=True)
                    else: time.sleep(1+attempt)
    save(ROOT/'manifest.json',json.dumps(dict(decks=sources,faces=assets),indent=2).encode())
    print('Starter Commander:',len(lists),'cards,',len(cards),'unique names,',
          sum((ROOT/a['path']).exists() for a in assets),'cached faces')

if __name__ == '__main__':
    cache(decks_only='--decks-only' in sys.argv[1:])
