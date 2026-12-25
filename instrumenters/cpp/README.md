# CPP Instrumenter

A C/CPP instrumenter (built with clang) injecting recorder code which tracks variable declarations, changes, function enters, calls, exit values...
It is unaware of compiler (gcc, clang...), compilation method (make, cmake...), OS (Linux, Windows, RTOS) and environment.

### Dependencies

- clang 22.1.8

### Compiling & Running

For compilation and testing are created the following scripts:

- `build.sh`
- `test.sh`

They have to be run from the directory they are placed in

#### Manual isntrumentation

```sh
clang++ -std=c++20 -o /dev/null \
     -fplugin=<path to root>/build/Instrumenter.so \
     -fplugin-arg-instrumenter-<path to root>/.debug \
     <list of files>
```

If it is a single file without a _main_ (and a main is needed) function add `-c`.

### Communication

file

### Files

- .c
- .cpp
- .h
- .hpp
