#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(WRITE_REFERENCE) || defined(READ_REFERENCE)
#include <fcntl.h>
#include <io.h>
#endif
typedef void Render(unsigned, unsigned, short *, int, int, int, int);
extern Render run_ref, run_new;
static unsigned long long total;
static unsigned blocks;
static void test(int rate, int start, int mode)
{
    const int sizes[] = {1,17,64,241,511,768,960,1024,2048};
    short a[2048], b[2048];
    unsigned seed = 0x654321u + (unsigned)(rate + start*7 + mode);
    for (int i=0; i<900; ++i) {
        int n = mode == 0 ? 768 : sizes[i%9];
        int p = start, tone = 40, level = 10;
        if (mode == 1) {
            tone = (i*13)%101;
            level = (i/90)%3 == 0 ? 100 : (i/90)%3 == 1 ? 1 : 0;
            p = (start + i/90)%7;
        } else if (mode == 2) {
            p = (start + i*3)%7;
            tone = (i%3 == 0) ? 0 : (i%3 == 1) ? 100 : i%101;
            level = (i*37)%101;
        } else if (mode == 3) {
            tone = (i/120)%2 ? 100 : 0;
            level = (i/180)%2 ? 0 : 100;
        } else if (mode == 4) {
            /* Interrupt a crossfade, then settle for several seconds. */
            int phase = i % 300;
            int voice = phase < 15 ? phase : 15;
            p = (start + i/300 + voice) % 7;
            level = i < 300 ? 9 : i < 600 ? 100 : 23;
            tone = (i/300)*47;
        }
        unsigned init = i == 0 ? (unsigned)rate : 0;
        memset(a,0x5a,sizeof a);
        memset(b,0xa5,sizeof b);
#ifdef READ_REFERENCE
        if (fread(a, sizeof(short), (size_t)n, stdin) != (size_t)n) {
            fputs("Incomplete reference stream\n", stderr);
            exit(2);
        }
#else
        run_ref(init,seed,a,n,p,tone,level);
#endif
#ifdef WRITE_REFERENCE
        if (fwrite(a, sizeof(short), (size_t)n, stdout) != (size_t)n) exit(2);
#else
        run_new(init,seed,b,n,p,tone,level);
        if (memcmp(a,b,(size_t)n*sizeof(short))) {
            for (int j=0; j<n; ++j) if (a[j]!=b[j]) {
                fprintf(stderr,"Mismatch rate=%d start=%d mode=%d block=%d offset=%d ref=%d new=%d\n",
                        rate,start,mode,i,j,a[j],b[j]);
                exit(1);
            }
        }
#endif
        total += (unsigned)n;
        ++blocks;
    }
}
int main(void)
{
#ifdef WRITE_REFERENCE
    if (_setmode(_fileno(stdout),_O_BINARY) == -1) return 2;
#elif defined(READ_REFERENCE)
    if (_setmode(_fileno(stdin),_O_BINARY) == -1) return 2;
#endif
    for (int r=0; r<2; ++r)
        for (int p=0; p<7; ++p)
            for (int m=0; m<5; ++m) test(r ? 44100 : 48000,p,m);
#ifdef WRITE_REFERENCE
    if (fflush(stdout)) return 2;
#else
#ifdef READ_REFERENCE
    if (getchar() != EOF || ferror(stdin)) return 2;
#endif
    printf("PASS memcmp: %llu samples, %llu bytes, %u blocks, 7 presets, 48/44.1 kHz\n",
           total,total*sizeof(short),blocks);
#endif
    return 0;
}
