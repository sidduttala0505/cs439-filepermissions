#include "fs/ext2.h"
#include "io/block_cache.h"
#include "lib/print.h"
#include "mm/vmm.h"

// A minimal, read-only ext2: enough to find and load programs.
//   Q: Which ext2 features does it leave out?
//   Q: Where does it find the superblock and the block group table?

Ext2::Ext2(StrongRef<BlockIO> device)
    : device(StrongRef<BlockIO>{new BlockCache(device, 31)}), root() {}

sync<StrongRef<Ext2>> Ext2::mount(StrongRef<BlockIO> device) {

  StrongRef<Ext2> fs{new Ext2(device)};

  SuperBlock sb;

  co_await device->read(1024, sb);
  fs->iNodeSize = sb.inode_size;
  fs->iNodesPerGroup = sb.inodes_per_group;
  fs->numberOfNodes = sb.inodes_count;
  fs->numberOfBlocks = sb.blocks_count;

  // Debug::printf("inodes_count %d\n",sb.inodes_count);
  // Debug::printf("blocks_count %d\n",sb.blocks_count);
  // Debug::printf("blocks_per_group %d\n",sb.blocks_per_group);
  // Debug::printf("inode_size %d\n",sb.inode_size);
  // Debug::printf("block_group_nr %d\n",sb.block_group_nr);
  // Debug::printf("first_inode %d\n",sb.first_inode);

  fs->blockSize = uint32_t(1) << (sb.log_block_size + 10);

  fs->nGroups =
      (sb.blocks_count + sb.blocks_per_group - 1) / sb.blocks_per_group;
  // Debug::printf("nGroups = %d\n",nGroups);
  ASSERT(fs->nGroups * sb.blocks_per_group >= sb.blocks_count);

  auto superBlockNumber = 1024 / fs->blockSize;
  // Debug::printf("super block number %d\n",superBlockNumber);

  auto groupTableNumber = superBlockNumber + 1;
  // Debug::printf("group table number %d\n",groupTableNumber);

  auto groupTableSize = sizeof(BlockGroup) * fs->nGroups;
  // Debug::printf("group table size %d\n",groupTableSize);

  fs->groupTable = new BlockGroup[fs->nGroups];
  auto cnt = co_await device->read_all(groupTableNumber * fs->blockSize,
                                       groupTableSize, (char *)fs->groupTable);
  ASSERT(uint64_t(cnt) == groupTableSize);

  fs->iNodeTables = new uint32_t[fs->nGroups];

  for (uint32_t i = 0; i < fs->nGroups; i++) {
    auto g = &fs->groupTable[i];

    fs->iNodeTables[i] = g->inode_table;

    // Debug::printf("group #%d\n",i);
    // Debug::printf("    block_bitmap %d\n",g->block_bitmap);
    // Debug::printf("    inode_bitmap %d\n",g->inode_bitmap);
    // Debug::printf("    inode_table %d\n",g->inode_table);
  }

  // Debug::printf("========\n");
  // Debug::printf("iNodeSize %d\n",iNodeSize);
  // Debug::printf("nGroups %d\n",nGroups);
  // Debug::printf("iNodesPerGroup %d\n",iNodesPerGroup);
  // Debug::printf("numberOfNodes %d\n",numberOfNodes);
  // Debug::printf("numberOfBlocks %d\n",numberOfBlocks);
  // Debug::printf("blockSize %d\n",blockSize);
  // for (unsigned i = 0; i < nGroups; i++) {
  //     Debug::printf("iNodeTable[%d] %d\n",i,iNodeTables[i]);
  // }

  // root = new Node(ide,2,blockSize);

  fs->root = co_await fs->get_node(2);

  // root->show("root");

  // root->entries([](uint32_t inode, char* name) {
  //     Debug::printf("%d %s\n",inode,name);
  // });

  // println(sb.uuid);
  // println(sb.volume_name);
  co_return fs;
}

Ext2::~Ext2() {
  delete[] iNodeTables;
  delete[] groupTable;

  // nobody else can reach the list any more, so no lock is needed
  LoadedNode *p = loaded.unshared();
  while (p != nullptr) {
    LoadedNode *next = p->next;
    delete p;
    p = next;
  }
}

sync<StrongRef<Node>> Ext2::get_node(uint32_t number) {
  ASSERT(number > 0);
  ASSERT(number <= numberOfNodes);

  // The lock is held until the node is in the list, so two callers
  // asking for the same new node can't both load it
  auto proof = co_await loaded;

  // Already loaded? Then hand out the same Node again
  LoadedNode *prev = nullptr;
  LoadedNode *p = proof.data();
  while (p != nullptr) {
    if (p->node->number == number) {
      // move it to the front, it will probably be asked for again soon
      if (prev != nullptr) {
        prev->next = p->next;
        p->next = proof.data();
        proof.data() = p;
      }
      co_return p->node;
    }
    prev = p;
    p = p->next;
  }

  // First time: read the i-node from disk
  auto index = number - 1;

  auto groupIndex = index / iNodesPerGroup;
  // Debug::printf("groupIndex %d\n",groupIndex);
  ASSERT(groupIndex < nGroups);
  auto indexInGroup = index % iNodesPerGroup;
  auto iTableBase = iNodeTables[groupIndex];
  ASSERT(iTableBase <= numberOfBlocks);
  // Debug::printf("iTableBase %d\n",iTableBase);
  auto nodeOffset = iTableBase * blockSize + indexInGroup * iNodeSize;
  // Debug::printf("nodeOffset %d\n",nodeOffset);

  auto out = StrongRef<Node>::make(number, blockSize, device);
  co_await device->read(nodeOffset, out->data);

  // remember it at the front of the list
  proof.data() = new LoadedNode{out, proof.data()};
  co_return out;
}

Node::~Node() {
  
  for (uint32_t s = 0; s < SHELF_COUNT; s++) {
    CachedPage *page = shelves[s].unshared();
    while (page != nullptr) {
      CachedPage *next = page->next;
      physMem.free(page->frame);
      delete page;
      page = next;
    }
  }
}

sync<int64_t> Node::read_cached(uint32_t offset, uint32_t n, char *buffer) {
  // stop at the in-memory size
  uint64_t size = data.size_low;
  if (offset >= size) {
    co_return 0;
  }
  uint64_t left = size - offset;
  if (left > n) {
    left = n;
  }

  uint64_t done = 0;
  while (left > 0) {
    uint64_t pos = uint64_t(offset) + done;
    uint64_t in_page = pos % FRAME_SIZE;
    uint64_t piece = FRAME_SIZE - in_page;
    if (piece > left) {
      piece = left;
    }
    CachedPage *page = co_await get_page(uint32_t(pos / FRAME_SIZE));
    const char *from = (const char *)VA{page->frame}.va() + in_page;
    memcpy(buffer + done, from, piece);
    done += piece;
    left -= piece;
  }
  co_return int64_t(done);
}

void Node::grow_to(uint64_t new_size) {
  LockGuard guard{size_lock};
  // a bigger write may have won the race
  if (new_size > data.size_low) {
    data.size_low = uint32_t(new_size);
  }
}

StrongRef<Node> Node::nameless() {
  StrongRef<Node> node = StrongRef<Node>::make(0, FRAME_SIZE, StrongRef<BlockIO>{});
  memset(&node->data, 0, sizeof(node->data));
  return node;
}

sync<CachedPage *> Node::get_page(uint32_t index) {
  uint32_t shelf = index % SHELF_COUNT;
  {
    auto proof = co_await shelves[shelf];
    CachedPage *p = proof.data();
    while (p != nullptr) {
      if (p->index == index) {
        co_return p;
      }
      p = p->next;
    }
  }

  // Not yet: a fresh frame (alloc gives zeros) with the file's bytes in it
  PPN frame = physMem.alloc();
  uint64_t start = uint64_t(index) * FRAME_SIZE;
  uint64_t size = data.size_low;
  if (start < size) {
    // only the bytes that exist, the rest of the page stays zero
    uint64_t n = size - start;
    if (n > FRAME_SIZE) {
      n = FRAME_SIZE;
    }
    char *bytes = (char *)VA{frame}.va();
    int64_t got = co_await read_all(uint32_t(start), uint32_t(n), bytes);
    ASSERT(got == int64_t(n));
  }

  // front of the shelf, locked again
  auto proof = co_await shelves[shelf];
  proof.data() = new CachedPage{index, frame, proof.data()};
  co_return proof.data();
}

////////////// NodeData //////////////

void NodeData::show(const char *what) {
  KPRINT("?\n", what);
  KPRINT("    mode 0x?\n", mode);
  KPRINT("    uid ?\n", Dec(uid));
  KPRINT("    gif ?\n", Dec(gid));
  KPRINT("    n_links ?\n", Dec(n_links));
  KPRINT("    n_sectors ?\n", Dec(n_sectors));
}

///////////// Node /////////////

sync<void> Node::get_symbol(char *buffer) {
  ASSERT(co_await is_symlink());
  auto sz = co_await size_in_bytes();
  if (sz < 60) {
    memcpy(buffer, &data.direct0, sz);
  } else {
    auto cnt = co_await read_all(0, sz, buffer);
    ASSERT(cnt == sz);
  }
}

sync<void> Node::read_block(uint32_t index, char *buffer) {
  // Check the size, not n_sectors: sparse files have holes.
  //   Q: How can a file have fewer blocks than its size implies?
  ASSERT(index < co_await size_in_blocks());

  const uint64_t refs = block_size / 4;

  // 0 means a hole (never written), at any level.
  uint32_t block_index = 0;

  if (index < 12) {
    uint32_t *direct = &data.direct0;
    block_index = direct[index];
  } else {
    // single, double or triple indirect
    uint64_t rest = index - 12;
    uint64_t reach = refs;
    int depth = 1;
    block_index = data.indirect_1;
    if (rest >= reach) {
      rest -= reach;
      reach *= refs;
      depth = 2;
      block_index = data.indirect_2;
    }
    if (rest >= reach) {
      rest -= reach;
      reach *= refs;
      depth = 3;
      block_index = data.indirect_3;
    }
    ASSERT(rest < reach);

    for (; depth > 0 && block_index != 0; depth--) {
      reach /= refs;
      const uint64_t slot = rest / reach;
      rest %= reach;
      co_await device->read(uint32_t(block_index * block_size + slot * 4),
                            block_index);
    }
  }

  if (block_index == 0) {
    memset(buffer, 0, block_size);
    co_return;
  }

  auto cnt =
      co_await device->read_all(block_index * block_size, block_size, buffer);
  ASSERT(cnt == block_size);
}

sync<void> Node::write_block(uint32_t, const char *) {
  MISSING();
  co_return;
}

sync<uint32_t> Node::find(const char *name) {
  uint32_t out = 0;

  co_await entries([&out, name](uint32_t number, const char *nm) {
    if (streq(name, nm)) {
      out = number;
    }
  });

  co_return out;
}

sync<uint32_t> Node::entry_count() {
  ASSERT(co_await is_dir());
  uint32_t count = 0;
  co_await entries([&count](uint32_t, const char *) { count += 1; });
  co_return count;
}

///////////// Ext2::find /////////////

sync<StrongRef<Node>> Ext2::find(StrongRef<Node> dir, const char *path) {
  ASSERT(co_await dir->is_dir());

  StrongRef<Node> node = (path[0] == '/') ? root : dir;

  while (true) {
    while (*path == '/') {
      path++;
    }
    if (*path == 0) {
      co_return node;
    }

    // node is about to be searched, so it must be a directory.
    if (!co_await node->is_dir()) {
      co_return {};
    }

    uint32_t len = 0;
    while (path[len] != 0 && path[len] != '/') {
      len++;
    }

    auto name = new char[len + 1];
    memcpy(name, (void *)path, len);
    name[len] = 0;

    uint32_t number = co_await node->find(name);
    delete[] name;

    if (number == 0) {
      co_return {};
    }
    node = co_await get_node(number);
    path += len;
  }
}
