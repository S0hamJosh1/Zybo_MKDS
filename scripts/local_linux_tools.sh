# Source this file from the project root when using downloaded local test tools.
toolroot="$(pwd)/build/tools/linux"
export PATH="$toolroot/usr/lib/llvm-14/bin:$toolroot/usr/bin:$PATH"
export LD_LIBRARY_PATH="$toolroot/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
