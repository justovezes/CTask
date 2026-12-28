#!/usr/bin/env python3
from pathlib import Path
from subprocess import check_output,check_call
import shutil,re,tempfile,os
root=Path(__file__).resolve().parents[1]
os.chdir(root)
os.environ['CCACHE_DISABLE']='1'
app='io.github.justovezes.CtaskStudio'
runtime='org.gnome.Platform'
version='51'
def run(*args): check_call(list(map(str,args)))
def out(*args): return check_output(list(map(str,args)),text=True).strip()
rt=Path(out('flatpak','info','--show-location',runtime+'//'+version))/'files'
temp=tempfile.TemporaryDirectory(dir=root)
work=Path(temp.name)
stage=work/'stage'
run('flatpak','build-init',stage,app,runtime,runtime,version)
base=stage/'files'
bin=base/'bin'
lib=base/'lib'
share=base/'share'
for folder in [bin,lib,share]: folder.mkdir(exist_ok=True)
run('cmake','-G','Ninja','-S','.', '-B',root/'build-flatpak','-DCMAKE_BUILD_TYPE=Release','-DBUILD_TESTING=OFF')
run('cmake','--build',root/'build-flatpak','-j4')
queue=[]
def install(src,dest):
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(src,dest)
    queue.append(dest)
install(root/'build-flatpak/ctask-studio',bin/'ctask-studio')
run('g++','-O2','-std=c++17','flatpak/x11.cpp','-o',bin/'xdotool',*out('pkg-config','--cflags','--libs','Qt6Gui','x11').split(),'-l:libXtst.so.6')
queue.append(bin/'xdotool')
(bin/'scrot').symlink_to('xdotool')
for name in ['ydotool','kdotool','grim','wl-copy']:
    install('/usr/bin/'+name,bin/name)
install('/usr/libexec/libinput/libinput-debug-events',bin/'libinput-debug-events')
(bin/'libinput').write_text('#!/bin/sh\n[ "$1" = debug-events ] || exit 1\nshift\nexec /app/bin/libinput-debug-events "$@"\n')
(bin/'libinput').chmod(0o755)
shutil.copytree('/usr/share/libinput',share/'libinput')
for lang in ['eng','por']:
    name=lang+'.traineddata'
    (share/'tessdata').mkdir(exist_ok=True)
    shutil.copy2('/usr/share/tesseract/tessdata/'+name,share/'tessdata'/name)
plugins=Path('/usr/lib64/qt6/plugins')
for pattern in ['platforms/libqxcb.so','platforms/libqwayland.so','platforms/libqoffscreen.so','wayland-shell-integration/libxdg-shell.so','wayland-decoration-client/*.so','wayland-graphics-integration-client/libqt-plugin-wayland-egl.so','xcbglintegrations/*.so','platformthemes/libqxdgdesktopportal.so']:
    for f in plugins.glob(pattern): install(f,lib/'plugins'/f.relative_to(plugins))
(bin/'qt.conf').write_text('[Paths]\nPrefix=/app\nPlugins=lib/plugins\n')
rtlib=rt/'lib/x86_64-linux-gnu'
while queue:
    obj=queue.pop()
    for dep in re.findall(r'NEEDED.*?\[(.*?)\]',out('readelf','-d',obj)):
        if (lib/dep).exists() or (rtlib/dep).exists() or (rt/'lib'/dep).exists(): continue
        install(Path('/usr/lib64')/dep,lib/dep)
for package in ['qt6-qtbase','qt6-qtwayland','tesseract','tesseract-common','leptonica','wl-clipboard','ydotool','kdotool','grim','libinput']:
    src=Path('/usr/share/licenses')/package
    if src.is_dir(): shutil.copytree(src,share/'licenses'/package)
for sub in ['applications','icons/hicolor/scalable/apps']:
    (share/sub).mkdir(parents=True,exist_ok=True)
(share/'applications'/(app+'.desktop')).write_text(f"""[Desktop Entry]
Type=Application
Name=Ctask Studio
Exec=ctask-studio
Icon={app}
Categories=Utility;Qt;
Terminal=false
""")
(share/'icons/hicolor/scalable/apps'/(app+'.svg')).write_text('<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128"><rect width="128" height="128" rx="28" fill="#103449"/><path d="M91 32a42 42 0 1 0 0 64" fill="none" stroke="#43ddc5" stroke-width="13"/><path fill="white" d="M56 41l40 23-40 23z"/></svg>')
run('flatpak','build-finish','--command=ctask-studio','--socket=x11','--socket=wayland','--share=ipc','--device=dri','--device=input','--filesystem=xdg-run/.ydotool_socket','--talk-name=org.kde.KWin','--talk-name=org.kde.kglobalaccel','--env=TESSDATA_PREFIX=/app/share/tessdata','--env=LIBINPUT_QUIRKS_DIR=/app/share/libinput','--env=QT_PLUGIN_PATH=/app/lib/plugins','--env=LD_LIBRARY_PATH=/app/lib',stage)
run('flatpak','build-export',work/'repo',stage,'stable')
bundle=root/'CtaskStudio-x86_64.flatpak'
run('flatpak','build-bundle','--runtime-repo=https://flathub.org/repo/flathub.flatpakrepo',work/'repo',work/bundle.name,app,'stable')
os.replace(work/bundle.name,bundle)
print(bundle,bundle.stat().st_size)
