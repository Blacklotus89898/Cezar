# LeetCode plan for embedded / networking C++ interviews

Chosen for this role: heavy on **bits, linked lists, data-structure design, parsing, graphs
(routing), concurrency**; light on DP. ★ = the core 60, do these first. 🔒 = LeetCode Premium.

**Standard for every problem:** say the approach and its complexity first → code in C++ without
autocomplete → walk through edge cases out loud (empty, 1 element, overflow, duplicates, NULL) → for
★ bit/list/string problems, also redo it in **C** → re-solve anything you needed hints for after
3 and 7 days.

In VS Code's Markdown preview the boxes are display-only. Tick them in the editor: `- [ ]` → `- [x]`.

## 1. Bit manipulation
- [ ] ★ 191 Number of 1 Bits (E): `v & (v-1)`
- [ ] ★ 190 Reverse Bits (E)
- [ ] ★ 231 Power of Two (E)
- [ ] ★ 136 Single Number (E): XOR
- [ ] ★ 268 Missing Number (E)
- [ ] ★ 338 Counting Bits (E)
- [ ] ★ 371 Sum of Two Integers (M): add with `^ & <<`
- [ ] ★ 393 UTF-8 Validation (M): byte-level protocol parsing
- [ ] 461 Hamming Distance (E)
- [ ] 137 Single Number II (M)
- [ ] 201 Bitwise AND of Numbers Range (M): common prefix, like a netmask
- [ ] 29 Divide Two Integers (M)

## 2. Linked lists
- [ ] ★ 206 Reverse Linked List (E): iterative + recursive, in C
- [ ] ★ 21 Merge Two Sorted Lists (E)
- [ ] ★ 141 Linked List Cycle (E)
- [ ] ★ 142 Linked List Cycle II (M)
- [ ] ★ 19 Remove Nth Node From End of List (M)
- [ ] ★ 160 Intersection of Two Linked Lists (E)
- [ ] ★ 138 Copy List with Random Pointer (M)
- [ ] ★ 23 Merge k Sorted Lists (H)
- [ ] 234 Palindrome Linked List (E)
- [ ] 143 Reorder List (M)
- [ ] 25 Reverse Nodes in k-Group (H)

## 3. Design a data structure
- [ ] ★ 146 LRU Cache (M): see `modules/01-c-memory/ex05_list_lru`
- [ ] ★ 622 Design Circular Queue (M): see `ex03_ringbuf`
- [ ] ★ 706 Design HashMap (E): see `05-networking/ex03_l2_switch`
- [ ] ★ 155 Min Stack (M)
- [ ] ★ 232 Implement Queue using Stacks (E)
- [ ] ★ 380 Insert Delete GetRandom O(1) (M)
- [ ] ★ 208 Implement Trie (M): see `05-networking/ex02_lpm`
- [ ] 460 LFU Cache (H)
- [ ] 641 Design Circular Deque (M)
- [ ] 705 Design HashSet (E)
- [ ] 981 Time Based Key-Value Store (M)
- [ ] 359 Logger Rate Limiter 🔒 (E)
- [ ] 362 Design Hit Counter 🔒 (M)

## 4. Strings & parsing
- [ ] ★ 468 Validate IP Address (M): see `ex02_strings`
- [ ] ★ 8 String to Integer (atoi) (M)
- [ ] ★ 20 Valid Parentheses (E)
- [ ] ★ 3 Longest Substring Without Repeating Characters (M)
- [ ] ★ 49 Group Anagrams (M)
- [ ] 93 Restore IP Addresses (M)
- [ ] 71 Simplify Path (M)
- [ ] 165 Compare Version Numbers (M)
- [ ] 443 String Compression (M): in place
- [ ] 151 Reverse Words in a String (M): in place in C
- [ ] 7 Reverse Integer (M): overflow

## 5. Arrays & two pointers
- [ ] ★ 1 Two Sum (E)
- [ ] ★ 15 3Sum (M)
- [ ] ★ 11 Container With Most Water (M)
- [ ] ★ 238 Product of Array Except Self (M)
- [ ] ★ 53 Maximum Subarray (M)
- [ ] ★ 56 Merge Intervals (M)
- [ ] ★ 189 Rotate Array (M)
- [ ] 88 Merge Sorted Array (E)
- [ ] 283 Move Zeroes (E)
- [ ] 26 Remove Duplicates from Sorted Array (E)
- [ ] 48 Rotate Image (M)
- [ ] 54 Spiral Matrix (M)
- [ ] 289 Game of Life (M): store state in spare bits

## 6. Binary search
- [ ] ★ 704 Binary Search (E)
- [ ] ★ 33 Search in Rotated Sorted Array (M)
- [ ] ★ 34 Find First and Last Position of Element in Sorted Array (M)
- [ ] 153 Find Minimum in Rotated Sorted Array (M)
- [ ] 162 Find Peak Element (M)
- [ ] 69 Sqrt(x) (E)

## 7. Stacks, heaps, sliding windows
- [ ] ★ 215 Kth Largest Element in an Array (M)
- [ ] ★ 347 Top K Frequent Elements (M): "top talkers"
- [ ] ★ 239 Sliding Window Maximum (H)
- [ ] ★ 150 Evaluate Reverse Polish Notation (M)
- [ ] 295 Find Median from Data Stream (H): latency percentiles
- [ ] 739 Daily Temperatures (M)
- [ ] 227 Basic Calculator II (M)
- [ ] 621 Task Scheduler (M)
- [ ] 76 Minimum Window Substring (H)

## 8. Trees & tries
- [ ] ★ 104 Maximum Depth of Binary Tree (E)
- [ ] ★ 102 Binary Tree Level Order Traversal (M)
- [ ] ★ 98 Validate Binary Search Tree (M)
- [ ] ★ 236 Lowest Common Ancestor of a Binary Tree (M)
- [ ] ★ 297 Serialize and Deserialize Binary Tree (H): wire formats
- [ ] ★ 421 Maximum XOR of Two Numbers in an Array (M): a bitwise trie, the same structure as an LPM trie
- [ ] 226 Invert Binary Tree (E)
- [ ] 230 Kth Smallest Element in a BST (M)
- [ ] 105 Construct Binary Tree from Preorder and Inorder Traversal (M)
- [ ] 211 Design Add and Search Words Data Structure (M)

## 9. Graphs (routing)
- [ ] ★ 200 Number of Islands (M)
- [ ] ★ 133 Clone Graph (M)
- [ ] ★ 207 Course Schedule (M)
- [ ] ★ 743 Network Delay Time (M): **Dijkstra = OSPF/IS-IS SPF**
- [ ] ★ 787 Cheapest Flights Within K Stops (M): **Bellman-Ford = distance vector**
- [ ] ★ 684 Redundant Connection (M): union-find, the loop link (STP intuition)
- [ ] 1584 Min Cost to Connect All Points (M): spanning tree
- [ ] 1192 Critical Connections in a Network (H): bridges, single points of failure
- [ ] 1334 Find the City With the Smallest Number of Neighbors at a Threshold Distance (M): Floyd-Warshall
- [ ] 210 Course Schedule II (M)
- [ ] 994 Rotting Oranges (M): multi-source BFS / flooding

## 10. Concurrency
- [ ] ★ 1114 Print in Order (E)
- [ ] ★ 1115 Print FooBar Alternately (M)
- [ ] ★ 1116 Print Zero Even Odd (M)
- [ ] ★ 1226 The Dining Philosophers (M): deadlock avoidance
- [ ] ★ 1188 Design Bounded Blocking Queue 🔒 (M): see `03-concurrency/ex01_bounded_queue`
- [ ] 1117 Building H2O (M)
- [ ] 1195 Fizz Buzz Multithreaded (M)
- [ ] 1242 Web Crawler Multithreaded 🔒 (M)

## 11. Dynamic programming (light)
- [ ] ★ 70 Climbing Stairs (E)
- [ ] ★ 198 House Robber (M)
- [ ] ★ 322 Coin Change (M)
- [ ] 300 Longest Increasing Subsequence (M)
- [ ] 91 Decode Ways (M)
- [ ] 139 Word Break (M)
- [ ] 1143 Longest Common Subsequence (M)

## Systems classics LeetCode doesn't cover (practise these just as hard)
- [ ] `memmove`, `strlcpy`, strict `atoi`/IPv4 parse: `01-c-memory/ex02_strings`
- [ ] Ring buffer: `01-c-memory/ex03_ringbuf`
- [ ] Pool allocator / "design malloc": `01-c-memory/ex04_allocators`
- [ ] `container_of` + intrusive list: `01-c-memory/ex05_list_lru`
- [ ] `unique_ptr`, `vector`, `shared_ptr` from scratch: `02-cpp-core`
- [ ] Thread pool, lock-free SPSC queue: `03-concurrency`
- [ ] IPv4 checksum + safe packet parsing: `05-networking/ex01_packet`
- [ ] Longest-prefix-match trie: `05-networking/ex02_lpm`

**Pace:** 2–3 ★ problems a day, about 25 minutes each before a hint. The core 60 take about 3–4 weeks. Suggested order: sections 1 → 2 → 3 → 4 alongside Modules 01–02, then 5 → 11.
