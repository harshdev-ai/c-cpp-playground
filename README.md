# c-cpp-projects

Five standalone C and C++ programs built with zero external dependencies.

## Projects

| File | Lang | What it is |
| --- | --- | --- |
| `allocator.c` | C11 | Pool-based memory allocator (`my_malloc`, `my_free`, `my_calloc`, `my_realloc`) over a 1 MiB static arena with 16-byte alignment, block splitting, and coalescing. |
| `json.c` | C11 | Recursive-descent JSON parser and pretty-printer supporting `null`, booleans, numbers, strings (escapes, `\uXXXX`, surrogate pairs), arrays, and objects. |
| `hexdump.c` | C11 | Binary hex dump tool with ASCII sidebar and offset/length/width flags. |
| `thread_pool.cpp` | C++17 | Thread pool with `push(fn, args...)` returning `std::future` and graceful shutdown. Demo counts primes below 1,000,000 across worker threads. |
| `raytracer.cpp` | C++17 | Software ray tracer with diffuse, metal, and glass (Schlick dielectric) spheres, antialiasing, and gamma correction. Outputs `out.ppm` (640x360, 32 spp). |

## Build

```sh
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic allocator.c -o allocator
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic json.c -o json
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic hexdump.c -o hexdump
g++ -std=c++17 -O2 -Wall -Wextra -pthread thread_pool.cpp -o thread_pool
g++ -std=c++17 -O3 -Wall -Wextra raytracer.cpp -o raytracer
```

## Usage

```sh
./allocator
./thread_pool
./raytracer

./json file.json
cat file.json | ./json

./hexdump [-c cols] [-s offset] [-n len] [file]
./hexdump -c 16 -s 0x20 -n 64 binary.bin
```

`raytracer` writes `out.ppm` (ASCII P3 format) in the current directory.

## Requirements

- GCC or Clang with C11 and C++17 support
- POSIX threads (`-pthread`) for `thread_pool.cpp`
