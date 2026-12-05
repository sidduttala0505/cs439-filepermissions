#pragma once

#include "fs/ext2.h"
#include "lib/shared.h"

class Process;

// want: 4 read, 2 write, 1 exec
bool allowed(Process who, StrongRef<Node> node, int want);
