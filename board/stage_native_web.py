"""Materialize locked native Web modules for board/CMakeLists.txt, without checkout changes."""
import argparse
import io
import json
from pathlib import Path
import subprocess
import tarfile

MODULES = {
 "UICore":("UICore","f67aa01ad13fdd3c80c226a797ba7e464275c1b4","http"),
 "FamilyCore":("FamilyCore","e1cbf0586ca7d66c0cf84ae71865157199aafdbd","http"),
 "McztDevice":("DeviceResidences/McztDevice","9278103d8a5aa71b1b9a9152dc92b6b5c56cd4c9","http"),
 "TCM232Device":("DeviceResidences/TCM232Device","1832e427a044012ec9e0f65c6a21108f790a61f4","http"),
 "RayshiningDevice":("DeviceResidences/RayshiningDevice","93d12a6766252a5648decf303d76a822e1b47595","http"),
 "cdl5Device":("DeviceResidences/cdl5Device","fd78935748f4376708d7a181783bb4eee2f0e6f1","http"),
 "FixedTask":("TaskResidences","02118211aee68578a64caaa1f86013d94552d767","FixedTask/http"),
 "CycleTask":("TaskResidences","02118211aee68578a64caaa1f86013d94552d767","CycleTask/http"),
 "SnakeTask":("TaskResidences","02118211aee68578a64caaa1f86013d94552d767","SnakeTask/http"),
}
def main():
 p=argparse.ArgumentParser()
 p.add_argument("repo_root",type=Path)
 p.add_argument("destination",type=Path)
 a=p.parse_args()
 a.destination.mkdir(parents=True, exist_ok=False)
 for name,(repo,ref,source) in MODULES.items():
  raw=subprocess.check_output(["git","-C",str(a.repo_root/repo),"archive",ref,source])
  with tarfile.open(fileobj=io.BytesIO(raw)) as archive:
   files=0
   for member in archive:
    if not member.isfile(): continue
    relative=Path(member.name).relative_to(source)
    if ".." in relative.parts: raise ValueError(member.name)
    out=a.destination/name/"http"/relative
    out.parent.mkdir(parents=True,exist_ok=True)
    with archive.extractfile(member) as f: out.write_bytes(f.read())
    files+=1
   if not files: raise ValueError(f"no HTTP assets in {repo}@{ref}")
 (a.destination/"native-web-sources.json").write_text(json.dumps(MODULES,indent=2)+"\n",encoding="utf-8")
if __name__=="__main__":main()
