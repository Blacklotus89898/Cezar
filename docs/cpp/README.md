# C++ from zero to interview-ready: the mastery track

A 5-week path from "school-level and rusty" to the C++ you need for systems and
embedded interviews. It builds on the crash course: the existing
[lessons](../lessons/README.md) cover ownership (02) and concurrency (03), and this track
fills in everything around them. That means the language foundations, the object model, the STL,
templates, undefined behaviour and performance, and modern C++ (C++20/23).

**8 new exercises, 118 tests** in [`modules/08-cpp-mastery`](../../modules/08-cpp-mastery). Same
loop as the rest of the repo: the header comment is the lesson, the code is full of `TODO`s,
and reference solutions live on the `solutions` branch.

## The path

| # | Lesson | Exercises | Hours |
|---|---|---|---|
| C1 | [Foundations: the language itself](01-foundations.md) | `ex01_text`, `ex02_rational` | 8–10 |
| — | [Lesson 02: Modern C++ (RAII, copy/move, smart pointers)](../lessons/02-cpp-core.md) | `ex01_unique_ptr`, `ex02_vector`, `ex03_shared_ptr` | 6–8 |
| C2 | [The object model: layout, virtual, casts, elision](02-object-model.md) | `ex03_sso_string` | 6–8 |
| C3 | [The STL, properly](03-stl.md) | `ex04_lru_cache` | 6–8 |
| C4 | [Templates and generic programming](04-templates.md) | `ex05_type_traits`, `ex06_optional`, `ex07_function` | 10–12 |
| — | [Lesson 03: Concurrency](../lessons/03-concurrency.md) | `modules/03-concurrency` (4 exercises) | 6–8 |
| C5 | [Undefined behaviour, memory and performance](05-ub-memory-performance.md) | `ex08_flat_hash_map` | 6–8 |
| C6 | [Modern C++ (C++20/23) and the master question bank](06-modern-and-interview.md) | mock interviews | 6–8 |

## A month-plus schedule (about 2–3 focused hours on weekdays, more at weekends)

| Week | Learn | Build | Also every day |
|---|---|---|---|
| 1 | C1 all, Lesson 02 §1–5 | `ex01_text`, `ex02_rational`, `ex01_unique_ptr` | 1 LeetCode easy in C++ ([plan](../leetcode.md)) |
| 2 | Lesson 02 §6–12, C2 | `ex02_vector`, `ex03_shared_ptr`, `ex03_sso_string` | 1 LeetCode (easy/medium) |
| 3 | C3, C4 §1–9 | `ex04_lru_cache`, `ex05_type_traits` | 1 LeetCode medium |
| 4 | C4 §10–12, Lesson 03 | `ex06_optional`, `ex07_function`, `modules/03-concurrency` | 1 LeetCode medium |
| 5 | C5, C6 | `ex08_flat_hash_map`, then [telemetryd](../../projects/telemetryd/README.md) | Mock interview: C6 question bank, out loud |
| 6+ | Redo passes | Re-implement `ex02_vector`, `ex03_sso_string`, `ex04_lru_cache`, `ex07_function` **from a blank file** | Timed LeetCode mediums |

Mastery comes from **the redo pass**. If you can write `SsoString` and `Function` from a blank
file a week later, without looking, you know this material better than most people you'll
interview with.

## How to work a lesson

1. Read one section. **Type** every example into `~/play/x.cpp` (don't paste) and **predict the output before you run it**.
   ```bash
   g++ -std=c++17 -Wall -Wextra -g -fsanitize=address,undefined x.cpp -o x && ./x
   g++ -std=c++20 ...   # for C6 examples (gcc 11: concepts, ranges, coroutines, span; no std::format)
   ```
2. Answer **Check yourself** out loud before opening the answers.
3. Do the **warm-ups** in `~/play`.
4. Do the exercises:
   ```bash
   make test EX=ex01_text                # watch it fail
   make test EX=ex01_text T=parse_int    # focus on one test
   make MODE=asan test EX=ex01_text      # always, before calling it done
   git diff main solutions -- modules/08-cpp-mastery/ex01_text   # only after you pass
   ```
5. The **interview questions** at the end of each lesson: answer in under 60 seconds each, out loud.

## References worth your time

- **cppreference.com.** The reference, and more readable than the standard. Look up everything.
- *A Tour of C++* (Stroustrup, 3rd ed.): the whole language in 250 pages. Good for week 1.
- *Effective Modern C++* (Meyers): items 1–30 cover deduction, move and forwarding. Still the best on these.
- *C++ Templates: The Complete Guide* (Vandevoorde, Josuttis, Gregor, 2nd ed.): reference for C4.
- CppCon talks: "Back to Basics" track (any year). Chandler Carruth on performance and UB. Jason Turner's "C++ Weekly".
- [Compiler Explorer (godbolt.org)](https://godbolt.org): see what your code compiles to. Used throughout C2 and C5.
