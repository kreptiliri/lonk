# Switch distribution notice

The portable Lonk core in [src](../src/) remains available under the
[MIT license](../LICENSE). The Switch builds link that core or its headers
with [exlaunch](https://github.com/shadowninja108/exlaunch), licensed under
the GNU General Public License version 2. Distribute the combined Switch
binaries under **GPLv2**, with the GPLv2 text, copyright notices, complete
corresponding source and scripts used to control compilation and installation.
Keep the MIT notice with the core.

The manual CI artifact includes `COPYING`, `exlaunch.tar.gz` at the pinned
upstream revision, and `lonk.tar.gz` containing the core, adapter, local
compatibility patch, tests, workflow and build scripts. Extract both archives
side by side. From `lonk/switch`, run `make EXLAUNCH_DIR=../../exlaunch`
with the desired `LONK_PROFILE` and the toolchain pinned in
[build_docker.sh](build_docker.sh). The [build guide](README.md) describes
the profiles. Preserve these materials when redistributing a binary and
supply the corresponding changes for any modified build.

The package contains no game executable, stock process descriptor,
firmware, keys or game assets. The software comes without warranty.
