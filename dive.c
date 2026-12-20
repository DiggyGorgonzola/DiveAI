
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>
#include <string.h>
#include <omp.h>
#include <signal.h>
#include <errno.h>
#define MAX_THREADS 24
#define SCORE_BUCKETS 100000

static volatile sig_atomic_t stop_requested = 0;

void handleSignal(int sig) {
    stop_requested = 1;
}
static char OUTPUT[] = "score.txt";
static FILE OUTPUTFILE;
static uint64_t *histogram;


static double seed_penalty[30];

static double scoreLog[1000000];

void initScoreLog(void) {
    for (int i = 0; i < 1000000; i++)
        scoreLog[i] = log2((double)i + 1.0);
}

void initSeedPenalty(void) {
    for (int i = 0; i < 29; i++) {
        seed_penalty[i] = -pow(i,2);
    }
}


// =========================
//
// Diggy
//
// =========================


typedef struct {
    uint32_t board[16];
    uint32_t score;
    uint32_t seeds[30];
    bool boardstatechanged;
    uint16_t occupied;
    uint8_t seedslength;
} Diggy;






// =========================
//
// Evil RNG stuff I stole
//
// =========================
typedef struct {
    uint64_t state;
    uint64_t inc;
} RNG;

uint32_t pcg32(RNG *rng) {
    uint64_t oldstate = rng->state;

    rng->state = oldstate * 6364136223846793005ULL + rng->inc;

    uint32_t xorshifted = (uint32_t)(((oldstate >> 18u) ^ oldstate) >> 27u);

    uint32_t rot = oldstate >> 59u;

    return (xorshifted >> rot) | xorshifted << ((-rot) & 31);
}

void seedRNG(RNG *rng, uint64_t seed, uint64_t stream) {
    rng->state = 0;
    rng->inc = (stream << 1u) | 1u;

    pcg32(rng);
    rng->state += seed;
    pcg32(rng);
}

uint32_t randomRange(RNG *rng, uint32_t bound) {
    uint32_t threshold = -bound % bound;

    for (;;) {
        uint32_t r = pcg32(rng);

        if (r >= threshold)
            return r % bound;
    }
}
uint64_t splitmix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}










// =========================
//
// Print Board
//
// =========================
void print_board(Diggy diggy) {
    printf("\nSeeds:");

    for (int i = 0; i < (int)(sizeof(diggy.seeds)/sizeof(diggy.seeds[0])-1); i++) {
        if (diggy.seeds[i]>0) printf("%lld,", diggy.seeds[i]);
    }

    printf("\nScore:%lld\n", diggy.score);

    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            printf("%llu ",
                (unsigned long long)(diggy.board[x + 4*y])
            );
        }
        printf("\n");
    }
}




// =========================
//
// Misc
//
// =========================

static inline bool canMerge(uint32_t x, uint32_t y) {
    return (x == y || (x > y ? x % y == 0 : y % x == 0));
}


static inline void addSeed(Diggy *d, uint64_t seed) {
    uint32_t *seeds = d->seeds;
    int len = d->seedslength;

    int lower_bound = 0;
    int higher_bound = len;

    // binary search uwu
    while (lower_bound < higher_bound) {
        int mid = (lower_bound + higher_bound) >> 1;

        if (seeds[mid] < seed)lower_bound = mid + 1;
        else higher_bound = mid;
    }

    // skip if duplicate
    if (lower_bound < len && seeds[lower_bound] == seed) return;

    // overflow owo
    if (len >= 30) return;

    // shift the remaining elements so that u make space for the new seed >:3
    for (int i = len; i > lower_bound; i--) seeds[i] = seeds[i - 1];

    seeds[lower_bound] = seed;
    d->seedslength++;
}
static inline bool addNewTile(Diggy *d, int g[2], RNG *rng) {
    uint16_t empty = (uint16_t)~d->occupied;

    if (!empty) return false;
    if (!d->seedslength) return false;

    int count = __builtin_popcount(empty);
    int k = randomRange(rng, count);

    while (k--)empty &= empty - 1;

    int pos = __builtin_ctz(empty);

    uint32_t t = d->seeds[randomRange(rng, d->seedslength)];

    d->board[pos] = t;
    d->occupied |= (uint16_t)(1u << pos);

    g[0] = pos;
    g[1] = t;

    return true;
}
static inline void removeNewSeeds(Diggy *diggy) {
    uint8_t len = diggy->seedslength;
    uint32_t *seeds = diggy->seeds;
    uint32_t *bird = diggy->board;
    int write = 0;
    for (int s = 0; s < len;s++) {
        uint32_t seed = seeds[s];
        bool flag = false;
        for (int x = 0; x < 16; x++) if (bird[x] && seed) if (bird[x] % seed == 0) {
            flag = true;
            break;
        };
        if (flag) seeds[write++] = seed; // write the seed to the seeds array 
        else diggy->score += seed; // add the score ykytkyky
    }
    diggy->seedslength = write;
}






// =========================
//
// Stolen from Alex Fink's Github
//
// =========================

uint32_t extractPrimesFrom(Diggy *diggy, uint32_t n, int i) {
    if (i >= diggy->seedslength) return n;
        uint32_t seed = diggy->seeds[i];
    uint32_t min = extractPrimesFrom(diggy, n, i+1);
    while (n % seed == 0) {
        n /= seed;
        uint32_t comparandum = extractPrimesFrom(diggy, n, i+1);
        if (comparandum < min) min = comparandum;
    }
    return min;
}
int extractNewPrimes(Diggy *diggy, uint32_t n) {
    return extractPrimesFrom(diggy, n,0);
}
/*
GameManager.prototype.extractPrimesFrom = function(n, i) {
  if (i >= this.tileTypes.length) return n;
  var min = this.extractPrimesFrom(n, i+1);
  while (n % this.tileTypes[i] == 0) {
    n /= this.tileTypes[i];
    var comparandum = this.extractPrimesFrom(n, i+1);
    if (comparandum < min)
      min = comparandum;
  }
  return min;
}

GameManager.prototype.extractNewPrimes = function (n) {
  n = this.extractPrimesFrom(n, 0);
  if (n > 1)
    return [n];
  return [];
};
*/





// =========================
//
// Board manipulation
//
// =========================


const int starts[4] = {0, 3, 12, 0};
const int steps[4] = {4, -1, -4, 1};
const int lineOffsets[4] = {1, 4, 1, 4};
static inline void move(Diggy *d, int dir) {
    uint32_t newseeds[10];
    int k = 0;
    if (dir == -1) return;
    uint32_t *board = d->board;
    const int step = steps[dir];
    d->boardstatechanged = false;
    uint16_t occupied = 0;
    int out;
    uint32_t prev;
    for (int line = 0; line < 4; line++) {
        uint32_t *p = board + starts[dir] + line * lineOffsets[dir];
        uint32_t a[4] = {0,0,0,0};
        int out = 0;
        uint32_t prev = 0;

        // amazing cmc
       for (int i = 0; i < 4; i++) {
            uint32_t v = p[i * step];

            if (!v) continue;

            if (prev) {
                if (v && canMerge(prev, v)) {
                    uint32_t merged = prev + v;
                    d->score += prev < v ? prev : v;
                    uint32_t ns = extractNewPrimes(d, merged);
                    if (ns > 1) newseeds[k++] = ns;
                    a[out++] = merged;
                    prev = 0;
                    continue;
                }

                a[out++] = prev;
            }

            prev = v;
        }


        if (prev) a[out++] = prev;

        uint32_t *cell = p;

        for (int i = 0; i < 4; i++, cell += step) {
            uint32_t v = a[i];

            if (*cell != v) {
                d->boardstatechanged = true;
                *cell = v;
            }

            if (v)occupied |= 1u << (cell - board);
        }
        for (int i = 0; i < k; i++) {
            addSeed(d, newseeds[i]);
        }
    }
    d->occupied = occupied;
    if (d->boardstatechanged) removeNewSeeds(d);
}






// =========================
//
// Board state stuff
//
// =========================
static inline int isolation(const Diggy *d) {
    uint16_t occupied = d->occupied;

    uint16_t neighbors =
        ((occupied & 0xEEEE) >> 1) |
        ((occupied & 0x7777) << 1) |
        (occupied >> 4) |
        (occupied << 4);

    return __builtin_popcount(occupied & ~neighbors);
}
static inline int numMerges(const Diggy *d) {
    uint16_t occ = d->occupied;
    const uint32_t *b = d->board;
    int count = 0;

    for (int i = 0; i < 16; i++) {
        uint32_t a = b[i];
        if (!a) continue;

        int j = i + 1;
        while (j < (i & ~3) + 4 && !(occ & (1u << j))) j++;

        if (j < (i & ~3) + 4) count += (b[j] && canMerge(a, b[j]));

        j = i + 4;
        while (j < 16 && !(occ & (1u << j))) j += 4;

        if (j < 16) count += (b[j] && canMerge(a, b[j]));
    }

    return count;
}
static inline bool isOver(Diggy *diggy) {
    if (diggy->occupied != 0xFFFF) return false; // its not over if there's empty spaces :3

    uint32_t *board = diggy->board;
    // assuming there's no empty spaces, it checks to see if there are any directly adjacent merges
    for (int i = 0; i < 16; i++) {
        int a = board[i];
        if (a == 0) continue;
        if (i % 4 != 3) if (canMerge(a,board[i+1])) return false;
        if (i < 12) if (canMerge(a,board[i+4])) return false;
    }
    return true;
}
static inline int getEmptyCount(const Diggy *d) {
    return 16 - __builtin_popcount(d->occupied);
}
















// =========================
//
// AI Base
//
// =========================



static inline double chanceNode(Diggy *diggy, int depth);
double expectimax(Diggy *diggy, int depth, bool chancenode);
typedef struct {
    Diggy dig;
    RNG rng;
    char replay[10000];
    int moves;
} DIGGER; //sorry


//stupid evaluation function
double evaluate(Diggy *diggy) {
    uint32_t* seeds = diggy->seeds;
    uint8_t seedslen = diggy->seedslength;
    uint16_t empty = (uint16_t)~diggy->occupied;
    uint8_t empy = __builtin_popcount(empty);
    return  1*empy
            +25*log2(diggy->score+1.0)
            +7*(empy>0?numMerges(diggy)/(double)(16-empy):0)
            +.1*seed_penalty[seedslen]
            +.05*(seedslen>1?seeds[seedslen-1]/(double)seeds[seedslen-2]:0)
            -.6*isolation(diggy) 
    ;
}

int getBestMove(DIGGER *digger, int depth, bool mutate, RNG *rng) {
    if (isOver(&digger->dig)) return 0;
    int bestMove = -1;
    double bestValue = -INFINITY;
    {
        //simulates every first level move before going to chancenode
        for (int direction = 0; direction < 4; direction++) {
            Diggy diggling = digger->dig;
            diggling.boardstatechanged = false;
            move(&diggling,direction);

            if (!diggling.boardstatechanged) continue;


            double value = expectimax(&diggling,depth - 1 + (diggling.score > 50000?2:0),false);

            if (value > bestValue) {
                bestValue = value;
                bestMove = direction;
            }
        }
        if (bestValue == -INFINITY) bestMove = randomRange(rng, 4);
    }
    if (bestMove == -1) bestMove = randomRange(rng, 4);
    if (mutate) move(&digger->dig,bestMove);
    
    return bestMove;
}
double expectimax(Diggy *diggy, int depth, bool chancenode) {
    if (!depth) return evaluate(diggy);
    if (chancenode) {
        double bestValue = -INFINITY;
        for (int direction = 0; direction < 4; direction++) {
            Diggy diggling = *diggy;
            diggling.boardstatechanged = false;
            move(&diggling,direction);

            if (!diggling.boardstatechanged) continue;
            if (diggling.seedslength >= 30) continue;

            bestValue = fmax(bestValue, expectimax(&diggling, depth-1,false));
        }
        return bestValue;
    }
    return chanceNode(diggy, depth);
}
static inline double chanceNode(Diggy *d, int depth) {
    if (isOver(d)) return -INFINITY;

    uint16_t empty = (uint16_t)~d->occupied;
    const int q = __builtin_popcount(empty);

    if (!q) return expectimax(d, depth - 1, true);

    const int len = d->seedslength;
    if (!len) return evaluate(d);

    double expected = 0.0;

    uint32_t* bird = d->board;
    uint32_t* seats = d->seeds;
    while (empty) {
        int pos = __builtin_ctz(empty);
        empty &= empty - 1;

        d->occupied |= 1u << pos;

        for (int s = 0; s < len; s++) {
            bird[pos] = seats[s];
            expected += expectimax(d, depth - 1, true);
        }

        bird[pos] = 0;
        d->occupied &= ~(1u << pos);
    }

    return expected / ((double)q * len);
}
static inline bool appendReplay(DIGGER *digger,size_t *len,int direction,int tile,int value) {
    size_t remaining = sizeof(digger->replay) - *len;

    if (remaining <= 1)  return false;

    int written = snprintf(
        digger->replay + *len,
        remaining,
        "%d,%d,%d,%d;",
        direction,
        tile & 3,
        tile >> 2,
        value
    );

    if (written < 0 || (size_t)written >= remaining)return false;

    *len += (size_t)written;
    return true;
}

DIGGER run(int sd, uint64_t seed) {
    RNG rng;
    seedRNG(&rng, (uint64_t)seed ,seed ^ 0x9E3779B97F4A7C15ULL);
    Diggy d = {
        .board = {0},
        .score = 0,
        .seeds = {2},
        .occupied = 0,
        .seedslength = 1,
        .boardstatechanged = false,
    };
    int a = randomRange(&rng, 16);
    int b = randomRange(&rng, 15);
    while (b == a) b++;

    d.board[a] = 2;
    d.occupied |= 1ULL << a;
    d.board[b] = 2;
    d.occupied |= 1ULL << b;

    DIGGER digger = {0};

    digger.dig = d;
    digger.rng = rng;
    digger.moves = 0;

    size_t len = snprintf(
        digger.replay,
        sizeof(digger.replay),
        "%d,%d,%d,%d;",
        a & 3, a >> 2,
        b & 3, b >> 2
    );

    while (!isOver(&digger.dig)) {
        if (stop_requested) break;
        int direction = getBestMove(&digger, sd, true,&digger.rng);
        digger.moves++;
        int tiles[2];
        if (digger.dig.boardstatechanged && addNewTile(&digger.dig, tiles, &digger.rng)) appendReplay(&digger, &len, direction, tiles[0], tiles[1]);
    }
    return digger;
}






struct timespec start_time;












// =========================
//
// Main
//
// =========================

static uint64_t next_game = 0;
int main(int argc, char *argv[]) {
    // setup for writing to a file when ctrl c is pressed
    signal(SIGINT, handleSignal);

    // precompute the tables
    initScoreLog();
    initSeedPenalty();


    omp_set_num_threads(MAX_THREADS);

    histogram = calloc(SCORE_BUCKETS, sizeof(uint64_t));

    //some values for -w
    bool watching = false;
    int watch = 0;
    int watchcount = 0;

    unsigned long long  games = 0;

    time_t now = time(NULL);
    struct tm *t = localtime(&now);


    //get arguments
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-o") == 0)
        {
            if (i + 1 < argc)
                strcpy(OUTPUT,argv[++i]);
            else
            {
                printf("Error: -o requires a filename\n");
                return 1;
            }
        }
        else if (strcmp(argv[i], "-w") == 0)
        {
            if (i + 1 < argc) {
                watch = atoi(argv[++i]);
                watching = true;
            }
            else
            {
                printf("Error: -w requires a a number\n");
                return 1;
            }
        }
        else
        {
            errno = 0;
            char *end;

            unsigned long long parsed = strtoull(argv[i], &end, 10);

            if (errno == ERANGE || end == argv[i] || *end != '\0') {
                fprintf(stderr, "Invalid game count: %s\n", argv[i]);
                return 1;
            }

            games = (uint64_t)parsed;
            printf("Running %llu games\n", games);
        }
    }



    //get file
    FILE *OUTPUTFILE = fopen(OUTPUT, "w");
    if (OUTPUTFILE == NULL) return 1;


    uint64_t baseSeed = (uint64_t)time(NULL);
    printf("Available processors: %d\n", omp_get_num_procs());
    printf("Maximum threads: %d\n", omp_get_max_threads());




    uint64_t bestscore = 0;
    double avgscore = 1;
    uint64_t numgamesdone = 0;




    //evil parallelization
    next_game = 0;
    numgamesdone = 0;

    double start = omp_get_wtime();
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    struct timespec awa_uwu_time;
    #pragma omp parallel reduction(+:avgscore)
    {
        while (1) {
            int stop;

            #pragma omp atomic read
            stop = stop_requested;

            if (stop) break;

            uint64_t i;

            #pragma omp atomic capture
            {
                i = next_game;
                next_game++;
            }

            if (i >= games) break;

            uint64_t gameSeed = splitmix64(baseSeed * (uint64_t)i + baseSeed);

            DIGGER d = run(3, gameSeed);

            // Don't count games interrupted halfway through.
            if (stop_requested) break;

            avgscore += log((double)d.dig.score);

            #pragma omp critical
            {
                numgamesdone++;
                if (d.dig.score > watch) watchcount++;
                if (d.dig.score > bestscore) {
                    clock_gettime(CLOCK_MONOTONIC, &awa_uwu_time);
                    bestscore = d.dig.score;
                    printf("\x1b[1A\r\033[K\n\033[K\nGame %llu: %llu\nAfter: %fs\n%s\n\n\n",numgamesdone,(unsigned long long)d.dig.score,((awa_uwu_time.tv_sec-start_time.tv_sec) * 1000LL + (awa_uwu_time.tv_nsec-start_time.tv_nsec)/ 1000000LL)/1000.0,d.replay);
                } 
                uint64_t bucket = d.dig.score / 1000;
                if (bucket < SCORE_BUCKETS) histogram[bucket+1]++;

                printf("\x1b[1A\r\033[KGames done: %llu/%llu     %llu\n\033[KScores above %d: %d",numgamesdone,games,(unsigned long long)d.dig.score, watch, watchcount);
            }
        }
    }

    double end = omp_get_wtime();

    //write to file
    freopen(OUTPUT, "w", OUTPUTFILE);

    uint64_t num = numgamesdone;

    for (int c = 0; c <=bestscore/1000 + 1; c++) {
        num -= histogram[c];

        fprintf(OUTPUTFILE, "%d,%llu\n",
            c * 1000,
            (unsigned long long)num
        );
    }

    fflush(OUTPUTFILE);
    free(histogram);


    double elapsed = end - start;
    printf("\nBase seed: %llu", (unsigned long long)baseSeed);
    printf("\nAverage time taken: %f\n",elapsed / (float)numgamesdone);

    printf("Average score: %.2f\n", exp(avgscore / numgamesdone));
    fclose(OUTPUTFILE);
    return 0;
}
