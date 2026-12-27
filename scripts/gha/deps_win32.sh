#!/bin/bash
set -euo pipefail

archive="SDL2.zip"
source_dir="SDL2-$SDL_VERSION"

curl -fL "https://libsdl.org/release/SDL2-devel-$SDL_VERSION-VC.zip" -o "$archive"

# GitHub's windows-latest image does not guarantee that the Unix 'unzip'
# utility is installed. Python is available on the hosted Windows runner,
# so use its standard-library ZIP support instead.
python -c "import zipfile; zipfile.ZipFile(r'$archive').extractall('.')"

test -d "$source_dir"
mv "$source_dir" SDL2_VC
