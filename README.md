# ocsh: mini-shell in C

**Projet 3, Systèmes d'Exploitation (UIR / ESIN)**

`ocsh` is a small command interpreter (like Bash) written in C. It uses the
Linux system calls `fork`, `execvp`, `waitpid`, `pipe`, `dup2`, `open`,
`chdir` and `signal`.

**Group members:**
- Iyad El Nasri
- Ayoub Oulaya
- Aymane Fares

---

## How to run

You need Linux, or **WSL (Ubuntu)** on Windows, with `gcc` and `make`.

```bash
cd code
make          # build the program
./ocsh        # start the shell
```

On Windows, open **Ubuntu (WSL)** and go to the folder first:

```bash
cd "/mnt/c/Users/<your-name>/<folder>/code"
make
./ocsh
```

Other ways to use it:

```bash
./ocsh script.ocsh    # script mode: runs every line of the file
bash demo.sh          # automatic demo: types the commands for you
make clean            # delete the program
```

You can also put commands in `~/.ocshrc`. They run every time ocsh starts.

---

## Commands

| bash      | ocsh      | what it does            |
|-----------|-----------|-------------------------|
| `cd`      | `go`      | change directory        |
| `exit`    | `quit`    | leave the shell         |
| `pwd`     | `path`    | print current directory |
| `echo`    | `say`     | print text              |
| `help`    | `info`    | list the commands       |
| `history` | `past`    | list typed commands     |
| `ls`      | `list`    | list files              |
| `cat`     | `show`    | print a file            |
| `cp`      | `copy`    | copy a file             |
| `mv`      | `move`    | move / rename a file    |
| `rm`      | `del`     | delete a file           |
| `mkdir`   | `newdir`  | create a folder         |
| `touch`   | `newfile` | create an empty file    |
| `\|`      | `->`      | pipe                    |
|           | `osinfo`  | prints `Systèmes d'Exploitation -- UIR/ESIN` |
|           | `export`  | `export X=5`: child programs can see X |

Every other Linux program works too (`ps`, `wc`, `sort`, `sleep`...).

## What else it supports

| syntax | meaning |
|---|---|
| `a -> b` | pipe: the output of `a` goes into `b` |
| `> f`, `>> f`, `< f` | write to file, append to file, read from file |
| `cmd &` | run in the background (`$!` = its PID) |
| `X=5`, `$X`, `${X}` | variables |
| `$?` | exit code of the last command |
| `$(cmd)`, `` `cmd` `` | replaced by the output of `cmd` |
| `a ; b` | run `a` then `b` |
| `for i in 1 2 3 ; do say $i ; done` | loop |
| `while test $i -lt 3 ; do ... ; done` | loop while a command succeeds |
| `if cmd ; then ... ; else ... ; fi` | condition (exit code 0 = true) |
| prompt `ocsh>` | after `go test` it becomes `ocsh/test>` (shows where you are) |
| Ctrl-C | stops the running command, not the shell |
| Ctrl-D | leaves the shell |

---

## Demo

```
ocsh> list
ocsh> go ..
ocsh> path
ocsh> say hello > f.txt
ocsh> show f.txt
ocsh> show f.txt -> wc -l
ocsh> sleep 10 &
ocsh> ps
ocsh> osinfo
```

---

## How it works

1. **Read** a line with `fgets` and save it in the history. The prompt
   (`print_prompt`) shows where you are compared to the start folder:
   `ocsh>`, then `ocsh/test>` after `go test`.
2. **Expand** `$X`, `$?`, `$!` and `$(cmd)`. Command substitution uses
   `pipe` + `fork`.
3. **Split** the line into words. `->`, `>`, `<` and `&` are separate words.
4. **Builtins that change the shell** (`go`, `quit`, `export`, `X=5`) run
   inside the shell, with no fork. For example, `chdir` in a child would
   not move the parent.
5. **Everything else**: `fork` one child per command. The child plugs
   pipes and files into fd 0 / fd 1 with `dup2`, then calls `execvp`, which
   replaces the child's program. The parent closes the pipe ends and calls
   `waitpid` (or doesn't wait, for `&`).
6. **Signals**: the shell catches `SIGINT` so Ctrl-C doesn't kill it.
   `SIGCHLD` reaps finished background children with
   `waitpid(..., WNOHANG)`, so no zombies are left.

## Files

```
code/ocsh.c     the shell
code/Makefile   build rules (make / make clean)
code/demo.sh    automatic demo
README.md       this file
rapport.pdf     rapport (2-4 pages)
demo.mp4        demo video
```

## Limits

`for` / `while` / `if` must be written on one line and cannot be nested.
There is no Tab completion and no arrow-key history (use `past`).
