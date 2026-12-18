"""Reject any unexpected file in the P3 build, including agent resources."""
from pathlib import Path
import zipfile

root=Path('build/P3.10')
classes={'Bridge','Bridge$1','Bridge$Answer','Bridge$DecisionWatcher','Bridge$SeatPlayer','Setup$PriorityConstructed','Setup','Setup$TrainingBot',
         'Setup$QuickCommander','Setup$QuickConstructed','ReplayIds','ReplayIds$1','Project'}
allowed={'hearth','ids.jar'} | {'java/'+name+'.class' for name in classes}
files={str(p.relative_to(root)) for p in root.rglob('*') if p.is_symlink() or not p.is_dir()}
if allowed!=files or any((root/p).is_symlink() for p in files):
    raise SystemExit('FAIL unexpected package contents '+str(allowed^files))
with zipfile.ZipFile(root/'ids.jar') as jar:
    agent={'ReplayIds.class','ReplayIds$1.class'}
    if sorted(jar.namelist())!=sorted(agent|{'META-INF/MANIFEST.MF'}):
        raise SystemExit('FAIL unexpected agent resource')
    for name in agent:
        if jar.read(name)!=(root/'java'/name).read_bytes():
            raise SystemExit('FAIL stale agent')
print('PASS P3.10 package and agent asset allowlist')
