### POSTLE
a simple stack-based programming language. The compiler is written in c and translates postle to c

## Install

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

This installs `postle` to `/usr/local/bin`.

### Examples
#### 1.
```
{
    "Hello World" println
} main [->] let
```

"Hello World" is a string literal that is pushed onto stack:
["Hello World"]
then 'println' takes this string from the stack and prints it


#### 2.
```
{
    2 3 + println
} main [->] let
```
to stack pushes 2, 3
[2, 3]
than '+' takes 2 values and adds them:
[5]
than 'println' takes value and prints is
