# Lessons: learn first, then code

These lessons teach the material **before** you touch the exercises. Each module has one lesson.

> **Want C++ in depth (a month or more)?** Follow the [C++ mastery track](../cpp/README.md). It
> interleaves Lessons 02 and 03 with six more C++ lessons (C1–C6) and `modules/08-cpp-mastery`.

| Lesson | Before exercises in | Time to absorb |
|---|---|---|
| [01 C foundations & memory](01-c-memory.md) | `modules/01-c-memory` | 3–4 h |
| [02 Modern C++](02-cpp-core.md) | `modules/02-cpp-core` | 3–4 h |
| [03 Concurrency](03-concurrency.md) | `modules/03-concurrency` | 3 h |
| [04 OS internals](04-os-internals.md) | `modules/04-os-internals` | 3 h |
| [05 Networking](05-networking.md) | `modules/05-networking` | 3–4 h |
| [06 Debugging & profiling](06-debugging.md) | `modules/06-debugging-lab` | 2 h |
| [07 Capstone architecture](07-capstone.md) | `modules/07-capstone` | 1–2 h |

## How to study a lesson (this matters more than speed)

1. **Read a section.** Stop at each code block.
2. **Type the example yourself.** Don't copy-paste; typing is how syntax comes back.
   Use a scratch folder outside the repo:
   ```bash
   mkdir -p ~/play && cd ~/play
   # C:    gcc -std=c11 -Wall -Wextra -g x.c -o x && ./x
   # C++:  g++ -std=c++17 -Wall -Wextra -g x.cpp -o x && ./x
   # add -fsanitize=address,undefined to catch memory bugs while you learn
   ```
3. **Predict, then run.** Before running anything, say what it will print. Being wrong is where the learning happens.
4. **Check yourself.** Answer the questions out loud before expanding the answers.
5. **Warm-ups.** Solve them in `~/play`. Only look at the solution after you have something that runs.
6. **Exercise game plan.** Read it, then go to the real exercise and make the tests pass.
7. **Interview questions.** Answer them in under 60 seconds each, out loud. If you can't, reread that section.

In VS Code, **Ctrl+Shift+V** opens the rendered preview of a lesson. **Ctrl+K V** opens it side by side with your code.

> **Rusty is normal.** Nobody writes `memmove` from memory after two years away. The goal is
> that by the end of each lesson you can **explain** every concept, and by the end of each
> exercise you can **write** it.
