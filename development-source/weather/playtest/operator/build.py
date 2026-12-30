"""Build the credential-free private operator ZIP from its source allowlist."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile


SOURCE = Path(__file__).resolve().parent
PROJECT = SOURCE.parents[3]
IMPORTER = 'Import-PrivateWeatherPlayer.exe'
PACKET = ('private_pair.py', 'Start-PrivateWeatherPair.cmd', 'README.md', 'Import-PrivateWeatherPlayer.cs')
SERVICE = ['services/__init__.py',
           *(f'services/accounts/{module}.py' for module in ('__init__', 'http', 'store', 'weather')),
           *(f'services/ranking/{module}.py' for module in ('__init__', 'rating', 'store', 'tournament'))]


def build(destination, verified_importer):
    destination = destination.resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        raise FileExistsError(destination)
    with tempfile.TemporaryDirectory(prefix='weather-pair-build-', dir=destination.parent) as work:
        work = Path(work)
        executable = verified_importer
        if executable is None:
            executable = work/IMPORTER
            compiler = Path(os.environ['SystemRoot'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
            subprocess.run([compiler, '/nologo', '/optimize+', '/nowarn:0649', '/target:exe', '/platform:anycpu',
                            '/reference:System.Security.dll', '/reference:System.Windows.Forms.dll',
                            '/reference:System.Runtime.Serialization.dll', '/out:'+str(executable),
                            SOURCE/'Import-PrivateWeatherPlayer.cs'], cwd=work, check=True)
        files = {name: SOURCE/name for name in PACKET}
        files.update({name: PROJECT/name for name in SERVICE})
        files[IMPORTER] = executable
        archive = work/destination.name
        with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED) as package:
            for name, path in files.items():
                package.write(path, 'SaberTrials-PrivateWeather-Operator/'+name)
        with zipfile.ZipFile(archive) as package:
            if package.testzip():
                raise ValueError('Operator ZIP integrity check failed')
        archive.rename(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--verified-importer', type=Path, help='Package the exact participant executable already tested.')
    args = parser.parse_args()
    build(args.output, args.verified_importer)
