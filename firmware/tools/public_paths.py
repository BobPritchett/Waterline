"""Keep development machine paths out of source locations in release images."""
from pathlib import Path

Import("env")  # provided by PlatformIO/SCons

root = Path(env.subst("$PROJECT_DIR")).resolve().parent
paths = [(root, "Waterline"), (Path.home(), "home")]
for package in ("framework-arduinoespressif32", "framework-arduinoespressif32-libs"):
    location = env.PioPlatform().get_package_dir(package)
    if location:
        paths.append((Path(location).resolve(), package))
for prefix, replacement in paths:
    if not prefix.is_absolute():
        continue
    for path in {str(prefix), prefix.as_posix(), "/" + prefix.as_posix()}:
        env.Append(CCFLAGS=["-ffile-prefix-map=" + path + "=" + replacement])
