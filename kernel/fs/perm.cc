#include "fs/perm.h"

#include "proc/pcb.h"

bool allowed(Process who, StrongRef<Node> node, int want) {
  uint32_t mode = node->data.mode;

  if (who->uid == 0) {
    // root still needs an x bit to run a file
    bool dir = (mode >> 12) == 4;
    if ((want & 1) && !dir) {
      return (mode & 0111) != 0;
    }
    return true;
  }

  int bits;
  if (who->uid == node->data.uid) {
    bits = (mode >> 6) & 7;
  } else if (who->gid == node->data.gid) {
    bits = (mode >> 3) & 7;
  } else {
    bits = mode & 7;
  }
  return (bits & want) == want;
}
