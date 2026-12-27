/* 定数の条件で到達しない区間の試験 (docs/stage020-cxx.md 2 章)。区間の中に
 * ラベルや case があっても，外から落ちて入ってはならない */
int printf (const char *, ...);

int never;
int seen;

/* 到達しない if の中の，switch を持つ繰返し (GCC の recog.c の形) */
int loop_switch (int n)
{
    int i = 100, r = 0;
    if (0 && n) {
        for (i = 0; i < 3; i++)
            switch (n) {
            case 1:
                r += 10;
                break;
            default:
                r += 1000;
            }
    }
    return r + i;
}

int plain_switch (int n)
{
    int r = 0;
    if (0) {
        switch (n) {
        case 1:
            r = 1;
            break;
        case 2:
            r = 2;
        }
        r += 100;
    }
    return r;
}

/* 到達しない区間の中のラベルへ，外から飛び込む */
int jump_in (int n)
{
    int r = 0;
    if (n)
        goto in;
    if (0) {
        r += 1;
    in:
        r += 10;
    }
    return r + 1000;
}

int while_in (int n)
{
    int r = 0;
    if (n)
        goto in;
    while (0) {
        r += 1;
    in:
        r += 10;
    }
    return r + 1000;
}

int else_in (int n)
{
    int r = 0;
    if (n)
        goto in;
    if (1)
        r += 100;
    else {
    in:
        r += 10;
    }
    return r + 1000;
}

/* 外の switch の case が，到達しない if の中にある */
int case_in (int n)
{
    int r = 0;
    switch (n) {
    case 0:
        r += 1;
        if (0) {
        case 1:
            r += 10;
        }
        r += 100;
    }
    return r;
}

/* 到達しない区間の中の繰返しへ飛び込む */
int loop_in (int n)
{
    int r = 0, i = 5;
    if (n)
        goto in;
    if (0) {
        for (i = 0; i < 8; i++) {
            r += 1;
        in:
            r += 10;
        }
    }
    return r + i * 1000;
}

int do_in (int n)
{
    int r = 0;
    if (n)
        goto in;
    if (0)
        do {
            r += 1;
        in:
            r += 10;
        } while (r < 40);
    return r + 1000;
}

int main ()
{
    printf ("%d %d %d\n", loop_switch (0), loop_switch (1), loop_switch (2));
    printf ("%d %d %d\n", plain_switch (0), plain_switch (1), plain_switch (2));
    printf ("%d %d\n", jump_in (0), jump_in (1));
    printf ("%d %d\n", while_in (0), while_in (1));
    printf ("%d %d\n", else_in (0), else_in (1));
    printf ("%d %d %d\n", case_in (0), case_in (1), case_in (2));
    printf ("%d %d\n", loop_in (0), loop_in (1));
    printf ("%d %d\n", do_in (0), do_in (1));
    return 0;
}
