/* ocsh - mini shell in C (Projet 3, UIR/ESIN)
   Authors: Iyad El Nasri, Ayoub Oulaya, Aymane Fares */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#define MAX 1024   /* max length of a line */
#define NW  100    /* max number of words  */

char hist[100][MAX];   /* history (past) */
int nhist = 0;
char vname[50][64];    /* shell variables: names */
char vval[50][MAX];    /* shell variables: values */
int nvar = 0;
int last_status = 0;   /* $? */
int last_bg = 0;       /* $! */
int bg[100];           /* pids of background jobs */
int nbg = 0;
int interactive = 0;   /* 1 if someone types at a terminal */
char start_dir[MAX];   /* folder where ocsh started (for the prompt) */
char *alias_name[] = {"list", "show", "copy", "move", "del", "newdir", "newfile"};
char *alias_real[] = {"ls", "cat", "cp", "mv", "rm", "mkdir", "touch"};

void run_line(char *line);

/* a child ends with _exit (exit would also empty the stdin it shares
   with the parent, and the parent would read the same lines again) */
void child_exit(int code) {
    fflush(stdout);
    _exit(code);
}

/* prompt: ocsh>  then  ocsh/test>  after "go test" */
void print_prompt() {
    char cwd[MAX];
    int n = strlen(start_dir);
    if (getcwd(cwd, MAX) == NULL)
        printf("ocsh> ");
    else if (strncmp(cwd, start_dir, n) == 0 && (cwd[n] == '/' || cwd[n] == '\0'))
        printf("ocsh%s> ", &cwd[n]);            /* inside the start folder */
    else if (strcmp(cwd, "/") == 0)
        printf("ocsh:/> ");
    else
        printf("ocsh:%s> ", strrchr(cwd, '/') + 1);   /* outside: folder name */
    fflush(stdout);
}

/* Ctrl-C at the prompt: new prompt, the shell does not quit */
void on_sigint(int sig) {
    if (sig == SIGINT) {
        printf("\n");
        print_prompt();
    }
}

/* collect finished background children (no zombies) */
void reap_bg() {
    for (int i = 0; i < nbg; i++)
        if (bg[i] > 0 && waitpid(bg[i], NULL, WNOHANG) > 0)
            bg[i] = 0;
}

void on_sigchld(int sig) {
    if (sig == SIGCHLD)
        reap_bg();
}

/* remember a background pid (reuse a free place) */
void add_bg(int pid) {
    for (int i = 0; i < nbg; i++)
        if (bg[i] == 0) {
            bg[i] = pid;
            return;
        }
    if (nbg < 100) {
        bg[nbg] = pid;
        nbg++;
    }
}

/* value of a variable: our table, then the environment, else "" */
char *get_var(char *name) {
    for (int i = 0; i < nvar; i++)
        if (strcmp(vname[i], name) == 0)
            return vval[i];
    if (getenv(name) != NULL)
        return getenv(name);
    return "";
}

/* create or change a variable */
void set_var(char *name, char *value) {
    for (int i = 0; i < nvar; i++)
        if (strcmp(vname[i], name) == 0) {
            strcpy(vval[i], value);
            return;
        }
    if (nvar == 50 || strlen(name) >= 64) {
        fprintf(stderr, "ocsh: cannot create variable %s\n", name);
        return;
    }
    strcpy(vname[nvar], name);
    strcpy(vval[nvar], value);
    nvar++;
}

/* $(cmd) and `cmd`: run cmd in a child, its output comes back through a pipe */
void capture(char *cmd, char *out) {
    int fd[2];
    char tmp[MAX];
    int total = 0;
    pipe(fd);
    fflush(stdout);
    int pid = fork();
    if (pid == 0) {                        /* child: output into the pipe */
        close(fd[0]);
        dup2(fd[1], 1);
        close(fd[1]);
        run_line(cmd);
        child_exit(last_status);
    }
    close(fd[1]);                          /* parent: read everything */
    int n = read(fd[0], tmp, MAX);
    while (n > 0) {
        for (int i = 0; i < n; i++)
            if (total < MAX - 1) {         /* keep what fits */
                out[total] = tmp[i];
                total++;
            }
        n = read(fd[0], tmp, MAX);
    }
    close(fd[0]);
    waitpid(pid, NULL, 0);
    while (total > 0 && out[total - 1] == '\n')   /* drop the last \n */
        total--;
    out[total] = '\0';
}

/* replace $X ${X} $? $! $(cmd) `cmd` (nothing is replaced inside '...') */
void expand(char *in, char *out) {
    char name[MAX], val[MAX];
    int quote = 0, dquote = 0, j = 0;
    out[0] = '\0';
    for (int i = 0; in[i] != '\0' && j < MAX - 1; i++) {
        if (in[i] == '"' && quote == 0)
            dquote = !dquote;
        if (in[i] == '\'' && dquote == 0)
            quote = !quote;
        if (quote == 1 || (in[i] != '$' && in[i] != '`')) {   /* normal char */
            out[j] = in[i];
            j++;
            out[j] = '\0';
            continue;
        }
        int k = 0;
        if (in[i] == '`' || in[i + 1] == '(') {               /* `cmd` or $(cmd) */
            char end = '`';
            if (in[i] == '$') {
                end = ')';
                i++;
            }
            i++;
            while (in[i] != end && in[i] != '\0') {
                name[k] = in[i];
                k++;
                i++;
            }
            name[k] = '\0';
            capture(name, val);
        } else if (in[i + 1] == '?') {                        /* $? */
            sprintf(val, "%d", last_status);
            i++;
        } else if (in[i + 1] == '!') {                        /* $! */
            sprintf(val, "%d", last_bg);
            i++;
        } else {                                              /* $X or ${X} */
            int brace = 0;
            i++;
            if (in[i] == '{') {
                brace = 1;
                i++;
            }
            while (isalnum(in[i]) || in[i] == '_') {
                name[k] = in[i];
                k++;
                i++;
            }
            name[k] = '\0';
            if (brace == 0)
                i--;                       /* the for loop does i++ */
            if (k == 0 && brace == 0)
                strcpy(val, "$");          /* a lonely $ */
            else
                strcpy(val, get_var(name));
        }
        if (j + strlen(val) < MAX) {
            strcat(out, val);
            j = strlen(out);
        }
    }
}

/* add one character to out */
void add_char(char *out, int *j, char c) {
    out[*j] = c;
    *j = *j + 1;
}

/* put spaces around -> > >> < & (outside quotes), so "a->b" = "a -> b" */
void space_ops(char *in, char *out) {
    char q = 0;                            /* the open quote, or 0 */
    int j = 0;
    for (int i = 0; in[i] != '\0' && j < MAX - 5; i++) {
        if (q == 0 && (in[i] == '"' || in[i] == '\''))
            q = in[i];
        else if (in[i] == q)
            q = 0;
        if (q == 0 && in[i] == '-' && in[i + 1] == '>') {
            add_char(out, &j, ' ');
            add_char(out, &j, '-');
            add_char(out, &j, '>');
            add_char(out, &j, ' ');
            i++;
        } else if (q == 0 && (in[i] == '>' || in[i] == '<' || in[i] == '&')) {
            add_char(out, &j, ' ');
            add_char(out, &j, in[i]);
            if (in[i] == '>' && in[i + 1] == '>') {      /* >> */
                add_char(out, &j, '>');
                i++;
            }
            add_char(out, &j, ' ');
        } else
            add_char(out, &j, in[i]);
    }
    out[j] = '\0';
}

/* cut a line into words ("a b" is one word); words end with NULL for execvp */
int split(char *line, char *words[]) {
    int n = 0, i = 0;
    while (line[i] != '\0' && n < NW - 1) {
        while (line[i] == ' ' || line[i] == '\t')
            i++;
        if (line[i] == '\0')
            break;
        if (line[i] == '"' || line[i] == '\'') {      /* "a b" or 'a b' */
            char q = line[i];
            i++;
            words[n] = &line[i];
            while (line[i] != q && line[i] != '\0')
                i++;
        } else {                                       /* normal word */
            words[n] = &line[i];
            while (line[i] != ' ' && line[i] != '\t' && line[i] != '\0')
                i++;
        }
        n++;
        if (line[i] != '\0') {
            line[i] = '\0';                            /* end of the word */
            i++;
        }
    }
    words[n] = NULL;
    return n;
}

/* in a child: redirections (open + dup2), printing builtins, aliases, execvp */
void exec_cmd(char *args[]) {
    int first = -1;
    for (int i = 0; args[i] != NULL; i++) {
        int fd = -1, target = 1;          /* 1 = stdout, 0 = stdin */
        if (strcmp(args[i], ">") != 0 && strcmp(args[i], ">>") != 0 && strcmp(args[i], "<") != 0)
            continue;
        if (args[i + 1] == NULL) {
            fprintf(stderr, "ocsh: missing file name after %s\n", args[i]);
            child_exit(1);
        }
        if (strcmp(args[i], ">") == 0)
            fd = open(args[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (strcmp(args[i], ">>") == 0)
            fd = open(args[i + 1], O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (strcmp(args[i], "<") == 0) {
            fd = open(args[i + 1], O_RDONLY);
            target = 0;
        }
        if (fd < 0) {
            perror(args[i + 1]);
            child_exit(1);
        }
        dup2(fd, target);                 /* fd 0 or 1 now points to the file */
        close(fd);
        if (first == -1)
            first = i;
        i++;                              /* skip the file name */
    }
    if (first != -1)
        args[first] = NULL;               /* the command stops before > or < */
    if (args[0] == NULL)
        child_exit(0);

    if (strcmp(args[0], "say") == 0) {                       /* echo */
        for (int i = 1; args[i] != NULL; i++) {
            if (i > 1)
                printf(" ");
            printf("%s", args[i]);
        }
        printf("\n");
        child_exit(0);
    }
    if (strcmp(args[0], "path") == 0) {                      /* pwd */
        char cwd[MAX];
        getcwd(cwd, MAX);
        printf("%s\n", cwd);
        child_exit(0);
    }
    if (strcmp(args[0], "past") == 0) {                      /* history */
        for (int i = 0; i < nhist; i++)
            printf("%4d  %s\n", i + 1, hist[i]);
        child_exit(0);
    }
    if (strcmp(args[0], "osinfo") == 0) {
        printf("Systèmes d'Exploitation -- UIR/ESIN\n");
        child_exit(0);
    }
    if (strcmp(args[0], "info") == 0) {                      /* help */
        printf("builtins: go quit path say info past osinfo export\n");
        printf("aliases : list show copy move del newdir newfile\n");
        printf("a -> b (pipe)   > >> < (redirect)   cmd & (background)\n");
        printf("$VAR ${VAR} $? $! $(cmd) `cmd`   NAME=value\n");
        printf("for X in a b ; do cmd ; done\n");
        printf("while cmd ; do cmd ; done\n");
        printf("if cmd ; then cmd ; else cmd ; fi\n");
        child_exit(0);
    }
    for (int k = 0; k < 7; k++)                              /* list -> ls ... */
        if (strcmp(args[0], alias_name[k]) == 0)
            args[0] = alias_real[k];
    execvp(args[0], args);                /* replaces the child by the program */
    fprintf(stderr, "ocsh: %s: command not found\n", args[0]);
    child_exit(127);                      /* only if execvp failed */
}

/* run words like  a x -> b y > f &  */
void run_pipeline(char *words[], int n) {
    int background = 0;
    if (n > 0 && strcmp(words[n - 1], "&") == 0) {
        background = 1;
        n--;
        words[n] = NULL;
    }
    if (n == 0)
        return;

    /* these change the shell itself, so they run here, without fork */
    if (strcmp(words[0], "go") == 0) {                       /* cd */
        char *dir = words[1];
        if (dir == NULL)
            dir = getenv("HOME");
        last_status = 1;
        if (dir == NULL)
            fprintf(stderr, "go: HOME not set\n");
        else if (chdir(dir) != 0)
            perror("go");
        else
            last_status = 0;
        return;
    }
    if (strcmp(words[0], "quit") == 0) {                     /* exit */
        if (words[1] != NULL)
            exit(atoi(words[1]));
        exit(last_status);
    }
    if (strcmp(words[0], "export") == 0) {                   /* export X=5 or X */
        for (int i = 1; i < n; i++) {
            char *eq = strchr(words[i], '=');
            if (eq != NULL) {
                *eq = '\0';
                set_var(words[i], eq + 1);
            }
            setenv(words[i], get_var(words[i]), 1);   /* children see it */
        }
        last_status = 0;
        return;
    }
    if (isalpha(words[0][0]) && strchr(words[0], '=') != NULL) {   /* X=5 */
        char value[MAX];
        char *eq = strchr(words[0], '=');
        *eq = '\0';
        strcpy(value, eq + 1);
        for (int i = 1; i < n; i++) {     /* X=$(say a b) gives 3 words */
            strcat(value, " ");
            strcat(value, words[i]);
        }
        set_var(words[0], value);
        last_status = 0;
        return;
    }

    int start[10], pids[10], fd[2];
    int ncmd = 1, prev = -1, status = 0;
    start[0] = 0;
    for (int i = 0; i < n && ncmd < 10; i++)     /* cut at -> */
        if (strcmp(words[i], "->") == 0) {
            words[i] = NULL;
            start[ncmd] = i + 1;
            ncmd++;
        }
    fflush(stdout);
    for (int k = 0; k < ncmd; k++) {
        if (k < ncmd - 1)
            pipe(fd);                     /* fd[0] = read end, fd[1] = write end */
        pids[k] = fork();
        if (pids[k] < 0) {
            perror("fork");
            last_status = 1;
            return;
        }
        if (pids[k] == 0) {               /* child */
            signal(SIGINT, SIG_DFL);
            if (background == 1)
                signal(SIGINT, SIG_IGN);
            if (prev != -1) {             /* read from the previous command */
                dup2(prev, 0);
                close(prev);
            }
            if (k < ncmd - 1) {           /* write into the next command */
                dup2(fd[1], 1);
                close(fd[0]);
                close(fd[1]);
            }
            exec_cmd(&words[start[k]]);
        }
        if (prev != -1)                   /* parent closes what it does not use */
            close(prev);
        if (k < ncmd - 1) {
            close(fd[1]);
            prev = fd[0];
        }
    }
    if (background == 1) {                /* do not wait */
        for (int k = 0; k < ncmd; k++)
            add_bg(pids[k]);
        last_bg = pids[ncmd - 1];
        printf("[bg] %d\n", last_bg);
        last_status = 0;
        return;
    }
    signal(SIGINT, SIG_IGN);              /* Ctrl-C is for the child, not us */
    for (int k = 0; k < ncmd; k++)
        waitpid(pids[k], &status, 0);
    if (interactive == 1)
        signal(SIGINT, on_sigint);
    else
        signal(SIGINT, SIG_DFL);
    if (WIFEXITED(status))
        last_status = WEXITSTATUS(status);
    else {
        last_status = 128 + WTERMSIG(status);     /* killed by a signal */
        printf("\n");
    }
}

/* commands separated by ';' (a for/while/if after ';' takes the rest) */
void run_list(char *text) {
    char buf[MAX], exp[MAX], sp[MAX];
    char *words[NW];
    int s = 0;
    strcpy(buf, text);
    for (int i = 0; ; i++) {
        if (i == s) {                     /* start of a command */
            while (buf[s] == ' ')
                s++;
            i = s;
            if (strncmp(&buf[s], "for ", 4) == 0 || strncmp(&buf[s], "while ", 6) == 0
                || strncmp(&buf[s], "if ", 3) == 0) {
                run_line(&buf[s]);
                return;
            }
        }
        if (buf[i] == ';' || buf[i] == '\0') {
            int end = 0;
            if (buf[i] == '\0')
                end = 1;
            buf[i] = '\0';
            expand(&buf[s], exp);
            space_ops(exp, sp);
            run_pipeline(words, split(sp, words));
            if (end == 1)
                break;
            s = i + 1;
        }
    }
}

/* copy into out the text between a and b, without spaces at the ends */
int between(char *line, char *a, char *b, char *out) {
    char *p = strstr(line, a);
    if (p == NULL)
        return 0;
    p = p + strlen(a);
    char *q = strstr(p, b);
    if (q == NULL)
        return 0;
    int k = 0;
    while (p < q) {                       /* copy from p up to q */
        out[k] = *p;
        k++;
        p++;
    }
    out[k] = '\0';
    while (k > 0 && out[k - 1] == ' ') {  /* remove spaces at the end */
        k--;
        out[k] = '\0';
    }
    int s = 0;                            /* remove spaces at the start */
    while (out[s] == ' ')
        s++;
    for (int t = 0; t <= k - s; t++)      /* move the text s places left */
        out[t] = out[t + s];
    return 1;
}

/* for / while / if written on one line, else a normal command list */
void run_line(char *line) {
    char a[MAX], b[MAX], c[MAX], exp[MAX];
    char *items[NW];
    while (line[0] == ' ')
        line++;
    if (line[0] == '\0' || line[0] == '#')
        return;
    if (strncmp(line, "for ", 4) == 0) {         /* for X in a b ; do cmd ; done */
        if (sscanf(line, "for %63s", c) != 1 || between(line, " in ", ";", a) == 0
            || between(line, "do ", "; done", b) == 0) {
            fprintf(stderr, "ocsh: use: for X in a b ; do cmd ; done\n");
            return;
        }
        expand(a, exp);
        int n = split(exp, items);
        for (int i = 0; i < n; i++) {
            set_var(c, items[i]);
            run_list(b);
        }
    } else if (strncmp(line, "while ", 6) == 0) {   /* while cond ; do cmd ; done */
        if (between(line, "while ", ";", a) == 0 || between(line, "do ", "; done", b) == 0) {
            fprintf(stderr, "ocsh: use: while cmd ; do cmd ; done\n");
            return;
        }
        run_list(a);
        while (last_status == 0) {               /* 0 = true */
            run_list(b);
            run_list(a);
        }
        last_status = 0;
    } else if (strncmp(line, "if ", 3) == 0) {      /* if c ; then x ; else y ; fi */
        if (between(line, "if ", ";", a) == 0 || between(line, "then ", "; fi", b) == 0) {
            fprintf(stderr, "ocsh: use: if cmd ; then cmd ; else cmd ; fi\n");
            return;
        }
        c[0] = '\0';
        char *e = strstr(b, "; else ");
        if (e != NULL) {
            strcpy(c, e + 7);
            *e = '\0';
        }
        run_list(a);
        if (last_status == 0)
            run_list(b);
        else
            run_list(c);
    } else
        run_list(line);
}

/* remove the \n at the end of a line read by fgets */
void cut_newline(char *line) {
    int len = strlen(line);
    if (len > 0 && line[len - 1] == '\n')
        line[len - 1] = '\0';
}

/* run every line of a file (script mode and ~/.ocshrc) */
int run_file(char *path) {
    char line[MAX];
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 0;
    while (fgets(line, MAX, f) != NULL) {
        cut_newline(line);
        run_line(line);
    }
    fclose(f);
    return 1;
}

/* the REPL: print prompt, read a line, run it, again */
int main(int argc, char *argv[]) {
    char line[MAX], rc[MAX];
    signal(SIGCHLD, on_sigchld);
    if (argc > 1) {                       /* script mode: ocsh script.ocsh */
        if (run_file(argv[1]) == 0)
            fprintf(stderr, "ocsh: cannot open %s\n", argv[1]);
        return last_status;
    }
    interactive = isatty(0);
    if (interactive == 1)
        signal(SIGINT, on_sigint);
    if (getcwd(start_dir, MAX) == NULL)
        start_dir[0] = '\0';
    if (getenv("HOME") != NULL) {         /* startup file ~/.ocshrc */
        sprintf(rc, "%s/.ocshrc", getenv("HOME"));
        run_file(rc);
    }
    while (1) {
        reap_bg();
        if (interactive == 1)
            print_prompt();
        if (fgets(line, MAX, stdin) == NULL)
            break;                        /* Ctrl-D */
        cut_newline(line);
        if (line[0] != '\0' && nhist < 100) {
            strcpy(hist[nhist], line);
            nhist++;
        }
        run_line(line);
    }
    return last_status;
}
