/*
 * readdpy - one Philco READ display console of the Stanford PDP-1, as a window.
 *
 * The emulator's READ IOT sends each console's picture over its philcoport, and takes the
 * console's keys and light pen back, as Using Philco READ describes word by word. This client
 * claims one console, draws what the beam draws on it, and sends the keyboard and the mouse,
 * which stands in for the light pen. Twelve copies show the twelve consoles.
 *
 * The picture is the points, vectors and characters received since the last end-of-pass
 * message. It is drawn once into a texture when the pass ends, and that texture is redrawn
 * every frame while the program keeps refreshing it. The characters are drawn by their strokes
 * from readglyphs.h, the table the IOT uses for the pen, so the two agree.
 *
 * The tube's phosphor was P28 (READ Theory and Operation, Feb 1965, p49, the Thomas 16M31P-28
 * of p21). No published decay curve for P28 has been found. Jankowiak's "Cathode Ray Tube
 * Phosphors Of Interest To The Experimenter" (2010) gives it as (Zn,Cd)S:Cu,Cl, yellow to
 * yellow-green, of medium to long persistence. READ's specification asks for the brightness of
 * "a P 7 or P 7 equivalent phosphor" (p10), and P7's long-persistence layer is the same
 * copper-activated zinc-cadmium sulfide. So the fade is t30dpy3's fit to P7's yellow-green
 * curve, RCA TPM-1508A page 13, in P7's yellow-green and without its blue flash. It is rebuilt,
 * not measured.
 *
 * Two threads run. The reader thread takes the IOT's messages and hands each finished pass
 * to the main thread under a mutex. The main thread handles the window, the keys and the
 * mouse, and draws 30 frames a second.
 *
 * 18-Dec-2026 Claude, initial version.
 * 20-Dec-2026 Claude, the renderer chosen as t30dpy3 chooses it, and -r.
 * 20-Dec-2026 Claude, strokes drawn the beam's width wide, 1.5 window pixels, so a window
 * smaller than the texture shows them at full brightness. A character's dot drawn larger.
 * 20-Dec-2026 Claude, the default window 1024 pixels, READ's grid and t30dpy's default.
 * 23-Dec-2026 Claude, a fade on the CPU for a renderer that can't do it, and no Vulkan behind
 * SDL's software renderer.
 * 23-Dec-2026 Claude, strokes all of one width, a border around the screen, and the default
 * window 1056 pixels to hold it.
 * 24-Dec-2026 Claude, the comments cleaned for release.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <math.h>
#ifdef _WIN32
#include "wincompat.h"
#else
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netdb.h>
#include "wincompat.h"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "readglyphs.h"

#define DEFAULTHOST "localhost"
#define DEFAULTPORT 3420
#define DEFAULTAPERTURE 17      // the pen's aperture in screen units, the IOT's default
#define CONSOLES 12

// The protocol's message types, Using Philco READ, "The clients".
#define MSGCLAIM 1
#define MSGKEY 2
#define MSGPEN 3
#define MSGACCEPT 0401
#define MSGREFUSE 0402
#define MSGPOINT 0421
#define MSGVECTOR 0422
#define MSGCHAR 0423
#define MSGPASS 0424
#define PENATSCREEN 1
#define PENSWITCH 2
#define REFUSETAKEN 1
#define REFUSENUMBER 2

// The Philco codes the keyboard sends that are not characters (READ Theory and Operation,
// table 5-1, p65-66).
#define CODESPACE 000
#define CODEUPPER 070
#define CODETAB 071
#define CODELOWER 072
#define CODERETURN 073
#define CODECALL 074
#define CODEBACKSPACE 077
#define CODENONE -1
#define UPPER 0100              // a table entry's case bit, as the executive holds a character

#define BORDER 16               // dark units around READ's grid, so a character in the first
                                // column stands clear of the window's edge
#define CENTER (512.0f + (float)BORDER) // the texture pixel of the screen's 0, on both axes
#define LOGICALSIZE (1024 + (2 * BORDER))
#define PICTUREPIXELS (LOGICALSIZE * LOGICALSIZE)
#define MINSIZE 256
#define DEFAULTSIZE LOGICALSIZE // one window pixel a unit
#define WINDOWMARGIN 128        // room left for the task bar and the title when the window shrinks
#define FRAMENS 33333333ULL     // 30 frames a second, the rate the fade table is fitted for
#define EVENTPOLLNS 1000000ULL  // events are handled this often while a frame waits
#define HOLDNS 100000000ULL     // a picture with no new pass for three frames begins to fade
#define READBUFSIZE 65536
#define MAXPRIMS 400000         // primitives a pass keeps, more are dropped
#define BEAMPIXELS 1.5f         // the beam's least width in window pixels, so a stroke survives the
                                // texture's scaling to the window at full brightness
#define BEAMMIN 1.0f            // the beam's least width in texture pixels

// The three brightnesses as the beam's intensity before the gamma, rebuilt. READ names three
// levels and gives no ratio (p56).
#define GAMMA 0.4545f
static const float brightLevels[4] = { 0.25f, 0.25f, 0.5f, 1.0f };

// P7's yellow-green, as t30dpy3 draws it.
static const float phosphorRgb[3] = { 179.0f / 255.0f, 225.0f / 255.0f, 0.0f };

// The fade's three terms, one row per tail length from 0.8 s to 2.7 s in steps of 0.1 s, as
// t30dpy3 fits them. Each frame a term's value v, 0 to 255, becomes round(v * n / 255) - s, at
// least 0. The picture is drawn into every term at full scale and the terms are added to the
// screen at their weights. Each row is a least-squares fit to the P7 yellow-green persistence
// curve of RCA TPM-1508A page 13, (1 + t / 16.9 ms)^-0.73, averaged over each 33 ms frame, over
// 0 to 400 ms, the range the curve is published for. Past 400 ms a row fades to black by its
// tail.
#define FADETERMS 3
#define FADETABLEFIRST 8        // the first row is for a tail of 0.8 s
#define DEFAULTTAIL 1.3f
#define MINWEIGHT 0.005f        // a term weighted less than this is not drawn

typedef struct FadeTerms {
    int life;                   // frames from 255 until the slowest term reads 0
    int n[FADETERMS];
    int s[FADETERMS];
    float w[FADETERMS];
} FadeTerms;

static const FadeTerms fadeTable[] = {
    { 25, {  30, 150, 250 }, { 0, 2, 8 }, { 0.244f, 0.001f, 0.759f } },
    { 27, {  30, 234, 252 }, { 0, 4, 8 }, { 0.283f, 0.001f, 0.722f } },
    { 30, {  80, 240, 254 }, { 0, 4, 8 }, { 0.333f, 0.011f, 0.665f } },
    { 32, {  90, 240, 253 }, { 0, 3, 7 }, { 0.339f, 0.001f, 0.667f } },
    { 37, { 100, 150, 253 }, { 0, 4, 6 }, { 0.211f, 0.153f, 0.634f } },
    { 40, {  90, 150, 254 }, { 0, 4, 6 }, { 0.130f, 0.257f, 0.611f } },
    { 43, {  60, 150, 253 }, { 0, 3, 5 }, { 0.096f, 0.295f, 0.609f } },
    { 43, {  60, 150, 253 }, { 0, 3, 5 }, { 0.096f, 0.295f, 0.609f } },
    { 47, {  50, 168, 254 }, { 0, 3, 5 }, { 0.126f, 0.295f, 0.578f } },
    { 52, {  50, 168, 253 }, { 0, 2, 4 }, { 0.127f, 0.296f, 0.577f } },
    { 52, {  50, 168, 253 }, { 0, 2, 4 }, { 0.127f, 0.296f, 0.577f } },
    { 58, {  60, 180, 254 }, { 0, 2, 4 }, { 0.155f, 0.299f, 0.546f } },
    { 58, {  60, 180, 254 }, { 0, 2, 4 }, { 0.155f, 0.299f, 0.546f } },
    { 64, {  60, 168, 250 }, { 0, 3, 2 }, { 0.138f, 0.271f, 0.591f } },
    { 66, {  60, 180, 253 }, { 0, 2, 3 }, { 0.155f, 0.299f, 0.546f } },
    { 66, {  60, 180, 253 }, { 0, 2, 3 }, { 0.155f, 0.299f, 0.546f } },
    { 71, {  60, 180, 251 }, { 0, 2, 2 }, { 0.163f, 0.274f, 0.563f } },
    { 75, {  70, 192, 254 }, { 0, 1, 3 }, { 0.184f, 0.308f, 0.507f } },
    { 75, {  70, 192, 254 }, { 0, 1, 3 }, { 0.184f, 0.308f, 0.507f } },
    { 79, {  70, 186, 252 }, { 0, 1, 2 }, { 0.178f, 0.286f, 0.536f } }
};
#define FADETABLEROWS ((int)(sizeof(fadeTable) / sizeof(fadeTable[0])))

// The keyboard. ASCII to the Philco code of the character it types, with UPPER for the upper
// case, or CODENONE. The characters ASCII shares with table 5-1 are on their keys, as the
// teletypes' table C of the THOR User's Manual (Stanford memo 39, p176) puts them.
// * is the times sign, _ the left arrow, . the center dot, ^ the up arrow, and ~ the similar sign.
// The grave accent is the open quote.
static const int asciiCodes[128] =
{
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    000, 076, 0120, -1, 0115, -1, 0175, 0121,               // sp ! " # $ % & '
    061, 055, 057, 065, 067, 062, 075, 003,                 // ( ) * + , - . /
    010, 011, 012, 013, 014, 015, 016, 017,                 // 0-7
    020, 021, 006, 056, 066, 060, 001, 0167,                // 8 9 : ; < = > ?
    -1, 0122, 0123, 0124, 0125, 0126, 0127, 0130,           // @ A-G
    0131, 0132, 0133, 0134, 0135, 0136, 0137, 0140,         // H-O
    0141, 0142, 0143, 0144, 0145, 0146, 0147, 0150,         // P-W
    0151, 0152, 0153, 005, -1, 002, 0107, 064,              // X Y Z [ \ ] ^ _
    0117, 022, 023, 024, 025, 026, 027, 030,                // ` a-g
    031, 032, 033, 034, 035, 036, 037, 040,                 // h-o
    041, 042, 043, 044, 045, 046, 047, 050,                 // p-w
    051, 052, 053, 0156, 0165, 0106, 0161, -1               // x y z { | } ~ rubout
};

// The characters ASCII lacks, on F1-F12 and on Shift with F1-F12, with table C's names.
typedef struct SpecialKey {
    int code;
    const char *nameP;
    const char *whatP;
} SpecialKey;

static const SpecialKey specialKeys[2][12] =
{
    {
        { 004, "", "greater than or equal" },
        { 063, "", "less than or equal" },
        { 054, "", "not equal" },
        { 007, "", "divide" },
        { 0154, "", "right arrow" },
        { 0104, "", "double arrow" },
        { 0101, "", "equivalence" },
        { 0112, "EPS", "element of" },
        { 0110, "ALP", "alpha" },
        { 0111, "DEL", "delta" },
        { 0113, "PI", "pi" },
        { 0114, "LAM", "lambda" }
    },
    {
        { 0102, "ICE", "included in or equal" },
        { 0103, "CTS", "contains" },
        { 0105, "ICT", "inclusion" },
        { 0155, "INT", "intersection" },
        { 0164, "UN", "union" },
        { 0166, "AND", "logical and" },
        { 0163, "OR", "logical or" },
        { 0160, "NOT", "logical not" },
        { 0157, "FAL", "for all" },
        { 0162, "TEX", "there exists" },
        { 0176, "", "partial" },
        { 0116, "STR", "star" }
    }
};

// One thing the beam drew.
typedef struct Prim {
    int type;                   // MSGPOINT, MSGVECTOR or MSGCHAR
    int x0, y0, x1, y1;         // screen units, +Y up. A character's place is x0, y0
    int code, upper, size;      // a character's
    int bright;                 // 1 to 3
} Prim;

typedef struct Picture {
    Prim *primsP;
    int count;
    int cap;
} Picture;

// The connection, shared by the two threads. The reader alone touches building. ready,
// readyNew and passNs are under lockP.
typedef struct Link {
    int sockFD;
    int console;
    SDL_Mutex *lockP;
    Picture building;
    Picture ready;
    bool readyNew;
    uint64_t passNs;            // SDL_GetTicksNS() at the last end of pass, 0 before the first
    uint64_t passes;
    uint64_t dropped;           // primitives past MAXPRIMS in a pass
    SDL_AtomicInt closed;       // the IOT closed the connection or sent nonsense
} Link;

// The fade done on the CPU, for a renderer that can't do it. Each array holds PICTUREPIXELS
// entries, row by row from the top.
typedef struct CpuFade {
    uint8_t *grayP;             // the last pass, gray at each brightness's level
    uint8_t *termsP[FADETERMS];
    uint32_t *pixelsP;          // the frame shown, ARGB8888
    SDL_Texture *textureP;      // pixelsP as the renderer draws it
    uint8_t decay[FADETERMS][256];      // a term's value one frame later
    uint16_t red[FADETERMS][256];       // the light a term's value adds, in 256ths
    uint16_t green[FADETERMS][256];
} CpuFade;

// The window and its drawing.
typedef struct Screen {
    SDL_Window *windowP;
    SDL_Renderer *rendererP;
    const char *rendererSettingP; // -r, NULL or "auto" for createRenderer()'s order
    SDL_Texture *pictureP;      // the last pass, gray at each brightness's level
    SDL_Texture *termsP[FADETERMS];
    const FadeTerms *fadeP;
    bool gpuFade;               // false when the renderer can't fade, cpuFade is then used
    CpuFade cpuFade;
    SDL_BlendMode maxMode;
    SDL_BlendMode subtractMode;
    float levels[4];            // each brightness's value, the gamma applied
    int idleFrames;
    bool fullscreen;
    bool border;
    SDL_FPoint *runP;           // scratch for a character's strokes
    float beam;                 // the beam's width, whole texture pixels, set at each pass
} Screen;

// The keyboard and the pen.
typedef struct Input {
    int lastCase;               // CODEUPPER or CODELOWER as last sent, CODENONE at the start
    bool penAtScreen;
    bool penSwitch;
    int penX, penY;
    int aperture;
} Input;

// A test script, -T, replayed through the event queue.
typedef struct Script {
    FILE *fileP;
    uint64_t resumeNs;
    uint64_t waitPasses;        // passes received before the script goes on, 0 for none
    char shotPath[1024];        // a screenshot to take after the next frame is drawn
    int line;
} Script;

typedef struct ReadDpy {
    Link link;
    Screen screen;
    Input input;
    Script script;
    bool quit;
} ReadDpy;

static volatile sig_atomic_t interrupted = 0;

static int openPort(const char *hostP, int port);
static bool sendWords(Link *linkP, const int32_t *wP, int n);
static int claimConsole(Link *linkP);
static bool readExactly(int fd, uint8_t *bufP, int len);
static int reader(void *argP);
static bool addPrim(Picture *picP, const Prim *primP);
static bool openScreen(Screen *scrP, int console, int size, bool sizeGiven, float tail);
static SDL_Renderer *createRenderer(Screen *scrP);
static SDL_Renderer *openRenderer(SDL_Window *windowP, const char *nameP);
static bool initializeGpuFade(Screen *scrP);
static bool initializeCpuFade(Screen *scrP);
static bool readPicture(Screen *scrP);
static void fadeOnCpu(Screen *scrP, bool live);
static void clearTerms(Screen *scrP);
static bool fadeTerm(Screen *scrP, int term);
static int fadeModel(int v, int n, int s);
static bool readTargetPixel(Screen *scrP, int *valueP);
static void drawPicture(Screen *scrP, const Picture *picP);
static void drawSpot(Screen *scrP, float x, float y);
static void drawStroke(Screen *scrP, float x0, float y0, float x1, float y1, float width);
static float firstPixel(float place, float width);
static void drawRun(Screen *scrP, int run, float width);
static void drawCharacter(Screen *scrP, const Prim *primP);
static void renderFrame(ReadDpy *rdP);
static void saveShot(ReadDpy *rdP);
static void handleEvent(ReadDpy *rdP, const SDL_Event *eventP);
static void handleKey(ReadDpy *rdP, const SDL_KeyboardEvent *keyP);
static void sendKey(ReadDpy *rdP, int code, SDL_Keymod mod);
static void sendPen(ReadDpy *rdP);
static void penFromEvent(ReadDpy *rdP, float wx, float wy);
static void runScript(ReadDpy *rdP);
static bool scriptLine(ReadDpy *rdP, char *lineP);
static void pushMouse(ReadDpy *rdP, Uint32 type, Uint8 button, int sx, int sy);
static void printKeys(void);
static void onSignal(int sig);
static void usage(void);

int
main(int argc, char **argv)
{
static ReadDpy rd;
SDL_Event event;
SDL_Thread *threadP;
const char *hostP;
uint64_t lastNs;
uint64_t nowNs;
uint64_t accumulator;
uint64_t sleepNs;
uint64_t slice;
float tail;
int port;
int size;
bool sizeGiven;
int opt;
int reason;
int status;

    hostP = DEFAULTHOST;
    port = DEFAULTPORT;
    size = DEFAULTSIZE;
    sizeGiven = false;
    tail = DEFAULTTAIL;
    memset(&rd, 0, sizeof(rd));
    rd.link.sockFD = -1;
    rd.input.lastCase = CODENONE;
    rd.input.aperture = DEFAULTAPERTURE;
    rd.screen.border = true;

    while( (opt = getopt(argc, argv, "a:c:h:knp:r:s:t:T:")) != -1 )
    {
        switch( opt )
        {
        case 'a':
            rd.input.aperture = atoi(optarg);
            if( (rd.input.aperture < 1) || (rd.input.aperture > 511) )
            {
                fprintf(stderr, "readdpy: the aperture is 1 to 511 screen units.\n");
                exit(1);
            }
            break;

        case 'c':
            rd.link.console = atoi(optarg);
            break;

        case 'h':
            hostP = optarg;
            break;

        case 'k':
            printKeys();
            exit(0);

        case 'n':
            rd.screen.border = false;
            break;

        case 'p':
            port = atoi(optarg);
            break;

        case 'r':
            rd.screen.rendererSettingP = optarg;
            break;

        case 's':
            size = atoi(optarg);
            sizeGiven = true;
            if( size < MINSIZE )
            {
                fprintf(stderr, "readdpy: the window is at least %d pixels.\n", MINSIZE);
                exit(1);
            }
            break;

        case 't':
            tail = (float)atof(optarg);
            if( (tail < 0.8f) || (tail > 2.7f) )
            {
                fprintf(stderr, "readdpy: the tail is 0.8 to 2.7 seconds.\n");
                exit(1);
            }
            break;

        case 'T':
            if( !(rd.script.fileP = fopen(optarg, "r")) )
            {
                fprintf(stderr, "readdpy: can't open the script %s, %s.\n", optarg, strerror(errno));
                exit(1);
            }
            break;

        default:
            usage();
            exit(1);
        }
    }

    if( (rd.link.console < 1) || (rd.link.console > CONSOLES) || (optind < argc) )
    {
        usage();
        exit(1);
    }

    if( winSockStartup() )
    {
        fprintf(stderr, "readdpy: Winsock initialization failed.\n");
        exit(1);
    }

    if( (rd.link.sockFD = openPort(hostP, port)) < 0 )
    {
        fprintf(stderr, "readdpy: can't connect to port %d on %s.\n", port, hostP);
        exit(1);
    }

    // The console is claimed before the window opens, so a refused console only prints why.
    reason = claimConsole(&rd.link);
    if( reason != 0 )
    {
        if( reason == REFUSETAKEN )
        {
            fprintf(stderr, "readdpy: console %d is taken by another client.\n", rd.link.console);
        }
        else if( reason == REFUSENUMBER )
        {
            fprintf(stderr, "readdpy: the emulator has no console %d.\n", rd.link.console);
        }
        else
        {
            fprintf(stderr, "readdpy: the emulator did not accept the claim.\n");
        }
        SOCKCLOSE(rd.link.sockFD);
        winSockCleanup();
        exit(2);
    }

    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);

    if( !SDL_Init(SDL_INIT_VIDEO) )
    {
        fprintf(stderr, "readdpy: SDL3 initialization failed, %s\n", SDL_GetError());
        exit(1);
    }

    if( !(rd.link.lockP = SDL_CreateMutex()) )
    {
        fprintf(stderr, "readdpy: can't create a mutex, %s\n", SDL_GetError());
        exit(1);
    }

    if( !openScreen(&rd.screen, rd.link.console, size, sizeGiven, tail) )
    {
        exit(1);
    }

    if( !(threadP = SDL_CreateThread(reader, "reader", &rd.link)) )
    {
        fprintf(stderr, "readdpy: can't create the reader thread, %s\n", SDL_GetError());
        exit(1);
    }

    // The frames are paced by a fixed delay, the remainder carried, as t30dpy3's are. The wait
    // is cut into slices so the pen moves without waiting for a frame.
    lastNs = SDL_GetTicksNS();
    accumulator = 0;
    while( !rd.quit && !interrupted && !SDL_GetAtomicInt(&rd.link.closed) )
    {
        nowNs = SDL_GetTicksNS();
        accumulator += (nowNs - lastNs);
        lastNs = nowNs;

        while( SDL_PollEvent(&event) )
        {
            handleEvent(&rd, &event);
        }
        runScript(&rd);

        if( accumulator < FRAMENS )
        {
            sleepNs = (FRAMENS - accumulator);
            while( (sleepNs > 0) && !rd.quit )
            {
                slice = (sleepNs < EVENTPOLLNS) ? sleepNs : EVENTPOLLNS;
                SDL_DelayNS(slice);
                sleepNs -= slice;
                while( SDL_PollEvent(&event) )
                {
                    handleEvent(&rd, &event);
                }
            }
        }

        accumulator -= FRAMENS;
        if( (int64_t)accumulator > (int64_t)FRAMENS )
        {
            accumulator = FRAMENS;
        }

        renderFrame(&rd);
    }

    status = 0;
    if( SDL_GetAtomicInt(&rd.link.closed) && !rd.quit && !interrupted )
    {
        fprintf(stderr, "readdpy: the emulator closed the connection.\n");
        status = 1;
    }
    if( rd.link.dropped )
    {
        fprintf(stderr, "readdpy: %llu primitives dropped, more than %d in a pass.\n",
            (unsigned long long)rd.link.dropped, MAXPRIMS);
    }

    // Shutting the socket down wakes the reader from its blocking read, closing it would not.
    SOCKSHUTDOWN(rd.link.sockFD);
    SDL_WaitThread(threadP, NULL);
    SOCKCLOSE(rd.link.sockFD);
    SDL_DestroyMutex(rd.link.lockP);
    SDL_Quit();
    winSockCleanup();
    return(status);
}

// Connects to the IOT's port with TCP_NODELAY, so a key and a pen sent together arrive
// together rather than the second waiting for the first's delayed acknowledgment.
// Returns the socket, or -1.
static int
openPort(const char *hostP, int port)
{
struct addrinfo hints;
struct addrinfo *resultP;
char portText[32];
int sockFD;
int one;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(portText, sizeof(portText), "%d", port);
    if( getaddrinfo(hostP, portText, &hints, &resultP) )
    {
        return(-1);
    }

    if( (sockFD = (int)socket(AF_INET, SOCK_STREAM, 0)) < 0 )
    {
        freeaddrinfo(resultP);
        return(-1);
    }

    if( connect(sockFD, resultP->ai_addr, (int)resultP->ai_addrlen) < 0 )
    {
        SOCKCLOSE(sockFD);
        freeaddrinfo(resultP);
        return(-1);
    }
    freeaddrinfo(resultP);

    one = 1;
    setsockopt(sockFD, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
    return(sockFD);
}

// Sends n words, least significant byte first.
// Returns false if the socket failed.
static bool
sendWords(Link *linkP, const int32_t *wP, int n)
{
uint8_t buf[32];
int i;
int sent;
int done;

    for( i = 0; i < n; ++i )
    {
        buf[(i * 4)] = (uint8_t)(wP[i] & 0xFF);
        buf[(i * 4) + 1] = (uint8_t)((wP[i] >> 8) & 0xFF);
        buf[(i * 4) + 2] = (uint8_t)((wP[i] >> 16) & 0xFF);
        buf[(i * 4) + 3] = (uint8_t)((wP[i] >> 24) & 0xFF);
    }

    for( done = 0; done < (n * 4); done += sent )
    {
        sent = (int)SOCKWRITE(linkP->sockFD, (buf + done), ((n * 4) - done));
        if( sent <= 0 )
        {
            return(false);
        }
    }
    return(true);
}

// Sends CLAIM and waits for the answer.
// Returns 0 when the console is accepted, REFUSETAKEN or REFUSENUMBER when it is refused, and
// -1 when the connection fails or answers with anything else.
static int
claimConsole(Link *linkP)
{
int32_t w[2];
uint8_t buf[8];
int32_t type;
int32_t value;

    w[0] = MSGCLAIM;
    w[1] = linkP->console;
    if( !sendWords(linkP, w, 2) || !readExactly(linkP->sockFD, buf, 8) )
    {
        return(-1);
    }

    type = (int32_t)(buf[0] | (buf[1] << 8) | (buf[2] << 16) | ((uint32_t)buf[3] << 24));
    value = (int32_t)(buf[4] | (buf[5] << 8) | (buf[6] << 16) | ((uint32_t)buf[7] << 24));
    if( (type == MSGACCEPT) && (value == linkP->console) )
    {
        return(0);
    }
    if( type == MSGREFUSE )
    {
        return(value);
    }
    return(-1);
}

// Reads len bytes from the socket.
// Returns false if it closed or failed first.
static bool
readExactly(int fd, uint8_t *bufP, int len)
{
int got;
int done;

    for( done = 0; done < len; done += got )
    {
        got = (int)SOCKREAD(fd, (bufP + done), (len - done));
        if( got <= 0 )
        {
            return(false);
        }
    }
    return(true);
}

// The reader thread. Takes the IOT's messages into the pass being built and hands a finished
// pass to the main thread. Ends when the socket closes or sends a message it does not know.
static int
reader(void *argP)
{
static uint8_t buf[READBUFSIZE];
Link *linkP;
Picture swap;
Prim prim;
int32_t w[7];
int have;
int got;
int pos;
int len;
int i;

    linkP = (Link *)argP;
    have = 0;
    for( ;; )
    {
        got = (int)SOCKREAD(linkP->sockFD, (buf + have), (READBUFSIZE - have));
        if( got <= 0 )
        {
            break;
        }
        have += got;

        for( pos = 0; (have - pos) >= 4; pos += (len * 4) )
        {
            w[0] = (int32_t)(buf[pos] | (buf[pos + 1] << 8) | (buf[pos + 2] << 16) |
                ((uint32_t)buf[pos + 3] << 24));
            switch( w[0] )
            {
            case MSGACCEPT:
            case MSGREFUSE:
                len = 2;
                break;

            case MSGPOINT:
                len = 4;
                break;

            case MSGVECTOR:
                len = 6;
                break;

            case MSGCHAR:
                len = 7;
                break;

            case MSGPASS:
                len = 1;
                break;

            default:
                fprintf(stderr, "readdpy: unknown message type %o from the emulator.\n", (unsigned)w[0]);
                SDL_SetAtomicInt(&linkP->closed, 1);
                return(0);
            }

            if( (have - pos) < (len * 4) )
            {
                break;
            }
            for( i = 1; i < len; ++i )
            {
                w[i] = (int32_t)(buf[pos + (i * 4)] | (buf[pos + (i * 4) + 1] << 8) |
                    (buf[pos + (i * 4) + 2] << 16) | ((uint32_t)buf[pos + (i * 4) + 3] << 24));
            }

            memset(&prim, 0, sizeof(prim));
            prim.type = w[0];
            switch( w[0] )
            {
            case MSGPOINT:
                prim.x0 = w[1];
                prim.y0 = w[2];
                prim.bright = w[3];
                break;

            case MSGVECTOR:
                prim.x0 = w[1];
                prim.y0 = w[2];
                prim.x1 = w[3];
                prim.y1 = w[4];
                prim.bright = w[5];
                break;

            case MSGCHAR:
                prim.x0 = w[1];
                prim.y0 = w[2];
                prim.code = (w[3] & 077);
                prim.upper = (w[4] ? 1 : 0);
                prim.size = (w[5] & 7);
                prim.bright = w[6];
                break;
            }

            if( (w[0] == MSGPOINT) || (w[0] == MSGVECTOR) || (w[0] == MSGCHAR) )
            {
                if( (prim.bright < 1) || (prim.bright > 3) )
                {
                    prim.bright = 1;
                }
                if( !addPrim(&linkP->building, &prim) )
                {
                    ++linkP->dropped;
                }
            }
            else if( w[0] == MSGPASS )
            {
                SDL_LockMutex(linkP->lockP);
                swap = linkP->ready;
                linkP->ready = linkP->building;
                linkP->building = swap;
                linkP->readyNew = true;
                linkP->passNs = SDL_GetTicksNS();
                ++linkP->passes;
                SDL_UnlockMutex(linkP->lockP);
                linkP->building.count = 0;
            }
        }

        memmove(buf, (buf + pos), (have - pos));
        have -= pos;
    }

    SDL_SetAtomicInt(&linkP->closed, 1);
    return(0);
}

// Adds a primitive to a picture, growing it as needed.
// Returns false if the picture is full or memory ran out.
static bool
addPrim(Picture *picP, const Prim *primP)
{
Prim *newP;
int cap;

    if( picP->count >= picP->cap )
    {
        if( picP->cap >= MAXPRIMS )
        {
            return(false);
        }
        cap = (picP->cap) ? (picP->cap * 2) : 4096;
        if( cap > MAXPRIMS )
        {
            cap = MAXPRIMS;
        }
        if( !(newP = realloc(picP->primsP, (cap * sizeof(Prim)))) )
        {
            return(false);
        }
        picP->primsP = newP;
        picP->cap = cap;
    }

    picP->primsP[picP->count++] = *primP;
    return(true);
}

// Opens the window, its renderer and its textures, and sets up the fade.
// Returns false, with the reason on stderr, if the window can't be made.
static bool
openScreen(Screen *scrP, int console, int size, bool sizeGiven, float tail)
{
SDL_PropertiesID propsID;
SDL_Rect bounds;
char title[64];
int row;
int i;

    // A window taller than the display, with room for the task bar, is made smaller unless its
    // size was asked for.
    if( !sizeGiven && SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &bounds)
        && (size > (bounds.h - WINDOWMARGIN)) && ((bounds.h - WINDOWMARGIN) >= MINSIZE) )
    {
        size = (bounds.h - WINDOWMARGIN);
    }

    snprintf(title, sizeof(title), "readdpy Philco console %d", console);
    if( !(propsID = SDL_CreateProperties()) )
    {
        fprintf(stderr, "readdpy: can't create window properties, %s\n", SDL_GetError());
        return(false);
    }
    SDL_SetStringProperty(propsID, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
    SDL_SetNumberProperty(propsID, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, size);
    SDL_SetNumberProperty(propsID, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, size);
    SDL_SetNumberProperty(propsID, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
        (Sint64)(SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | ((!scrP->border) ? SDL_WINDOW_BORDERLESS : 0)));
    scrP->windowP = SDL_CreateWindowWithProperties(propsID);
    SDL_DestroyProperties(propsID);
    if( !scrP->windowP )
    {
        fprintf(stderr, "readdpy: can't create the window, %s\n", SDL_GetError());
        return(false);
    }

    if( !(scrP->rendererP = createRenderer(scrP)) )
    {
        return(false);          // createRenderer() said why
    }
    SDL_SetRenderLogicalPresentation(scrP->rendererP, LOGICALSIZE, LOGICALSIZE,
        SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
    SDL_RenderClear(scrP->rendererP);
    SDL_ShowWindow(scrP->windowP);
    SDL_RenderPresent(scrP->rendererP);

    for( i = 0; i < 4; ++i )
    {
        scrP->levels[i] = powf(brightLevels[i], GAMMA);
    }

    // A character has at most READ_GLYPH_MAX strokes, so a run of them at most one more point.
    if( !(scrP->runP = malloc((READ_GLYPH_MAX + 1) * sizeof(SDL_FPoint))) )
    {
        fprintf(stderr, "readdpy: out of memory.\n");
        return(false);
    }

    if( !(scrP->pictureP = SDL_CreateTexture(scrP->rendererP, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_TARGET, LOGICALSIZE, LOGICALSIZE)) )
    {
        fprintf(stderr, "readdpy: can't create a render target, %s\n", SDL_GetError());
        return(false);
    }
    SDL_SetTextureScaleMode(scrP->pictureP, SDL_SCALEMODE_LINEAR);

    row = ((int)((tail * 10.0f) + 0.5f) - FADETABLEFIRST);
    if( row < 0 )
    {
        row = 0;
    }
    else if( row >= FADETABLEROWS )
    {
        row = (FADETABLEROWS - 1);
    }
    scrP->fadeP = &fadeTable[row];

    scrP->gpuFade = initializeGpuFade(scrP);
    if( !scrP->gpuFade && !initializeCpuFade(scrP) )
    {
        return(false);          // initializeCpuFade() said why
    }

    SDL_SetRenderTarget(scrP->rendererP, scrP->pictureP);
    SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
    SDL_RenderClear(scrP->rendererP);
    SDL_SetRenderTarget(scrP->rendererP, NULL);
    return(true);
}

// Opens the window's renderer, the one -r names, else SDL's choice if SDL_RENDER_DRIVER is
// set, else the first of opengl, opengles2 and software that opens, as t30dpy3 does.
// SDL tries vulkan and gpu before software, and when OpenGL can't open, those can land on
// lavapipe, far too slow, and probe every Vulkan driver installed, each of which may complain.
// Returns NULL, with the reason on stderr, if none opens.
static SDL_Renderer *
createRenderer(Screen *scrP)
{
SDL_Renderer *rendererP;
#ifndef _WIN32
static const char *orderP[] = { "opengl", "opengles2", "software" };
size_t i;
#endif

    if( scrP->rendererSettingP && strcmp(scrP->rendererSettingP, "auto") )
    {
        if( !(rendererP = openRenderer(scrP->windowP, scrP->rendererSettingP)) )
        {
            fprintf(stderr, "readdpy: can't create the %s renderer, %s\n", scrP->rendererSettingP,
                SDL_GetError());
        }
        return(rendererP);
    }

#ifndef _WIN32
    if( !SDL_GetHint(SDL_HINT_RENDER_DRIVER) )
    {
        for( i = 0; i < (sizeof(orderP) / sizeof(orderP[0])); ++i )
        {
            if( (rendererP = openRenderer(scrP->windowP, orderP[i])) )
            {
                return(rendererP);
            }
        }
    }
#endif

    // SDL's choice is used on Windows, where Direct3D comes first, when SDL_RENDER_DRIVER is
    // set, and as the last resort when none of the above opens.
    if( !(rendererP = SDL_CreateRenderer(scrP->windowP, NULL)) )
    {
        fprintf(stderr, "readdpy: can't create a renderer, %s\n", SDL_GetError());
    }
    return(rendererP);
}

// Opens the renderer SDL calls nameP.
// Returns NULL if it can't open, with the reason in SDL_GetError().
// Notes:
// - SDL's software renderer draws into the window's surface, and SDL makes that surface with a
//   second, accelerated renderer unless the hint is 0. Without OpenGL that is a Vulkan one,
//   which loads every Vulkan driver installed, and each may complain on stderr.
static SDL_Renderer *
openRenderer(SDL_Window *windowP, const char *nameP)
{
SDL_Renderer *rendererP;
bool software;

    software = !strcmp(nameP, SDL_SOFTWARE_RENDERER);
    if( software )
    {
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    }
    rendererP = SDL_CreateRenderer(windowP, nameP);
    if( !rendererP && software )
    {
        SDL_ResetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION);
    }
    return(rendererP);
}

// Sets up the fade's blend modes and one target per term, and checks that the renderer fades
// a term exactly as fadeModel() says, since the fit assumes it.
// Returns false if the renderer can't. The software renderer can't, having no custom blend modes.
static bool
initializeGpuFade(Screen *scrP)
{
int term;
int j;
int v;
int got;

    scrP->subtractMode = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_REV_SUBTRACT, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_REV_SUBTRACT);
    scrP->maxMode = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_MAXIMUM, SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE,
        SDL_BLENDOPERATION_MAXIMUM);
    if( !SDL_SetTextureBlendMode(scrP->pictureP, scrP->maxMode) )
    {
        return(false);
    }

    for( term = 0; term < FADETERMS; ++term )
    {
        if( !(scrP->termsP[term] = SDL_CreateTexture(scrP->rendererP, SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_TARGET, LOGICALSIZE, LOGICALSIZE)) )
        {
            return(false);
        }
        SDL_SetTextureBlendMode(scrP->termsP[term], SDL_BLENDMODE_ADD);
        SDL_SetTextureScaleMode(scrP->termsP[term], SDL_SCALEMODE_LINEAR);
        SDL_SetTextureColorModFloat(scrP->termsP[term], (scrP->fadeP->w[term] * phosphorRgb[0]),
            (scrP->fadeP->w[term] * phosphorRgb[1]), (scrP->fadeP->w[term] * phosphorRgb[2]));
    }

    for( term = 0; term < FADETERMS; ++term )
    {
        if( scrP->fadeP->w[term] < MINWEIGHT )
        {
            continue;
        }

        SDL_SetRenderTarget(scrP->rendererP, scrP->termsP[term]);
        SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(scrP->rendererP, 255, 255, 255, 255);
        SDL_RenderClear(scrP->rendererP);
        for( j = 0, v = 255; j <= scrP->fadeP->life; ++j )
        {
            if( !readTargetPixel(scrP, &got) || (got != v) )
            {
                SDL_SetRenderTarget(scrP->rendererP, NULL);
                return(false);
            }
            if( v == 0 )
            {
                break;
            }
            if( !fadeTerm(scrP, term) )
            {
                SDL_SetRenderTarget(scrP->rendererP, NULL);
                return(false);
            }
            v = fadeModel(v, scrP->fadeP->n[term], scrP->fadeP->s[term]);
        }
        if( v != 0 )
        {
            SDL_SetRenderTarget(scrP->rendererP, NULL);
            return(false);
        }
    }

    clearTerms(scrP);
    return(true);
}

// Sets up the fade on the CPU: its arrays, the texture that shows it, and its tables, which hold
// fadeModel()'s steps and the light initializeGpuFade()'s color weights give.
// Returns false, with the reason on stderr, if it can't be set up.
static bool
initializeCpuFade(Screen *scrP)
{
CpuFade *cpuP;
float light;
int term;
int v;

    cpuP = &scrP->cpuFade;
    cpuP->grayP = calloc(PICTUREPIXELS, 1);
    cpuP->pixelsP = malloc(PICTUREPIXELS * sizeof(uint32_t));
    if( !cpuP->grayP || !cpuP->pixelsP )
    {
        fprintf(stderr, "readdpy: out of memory.\n");
        return(false);
    }
    for( v = 0; v < PICTUREPIXELS; ++v )
    {
        cpuP->pixelsP[v] = 0xFF000000u;
    }

    for( term = 0; term < FADETERMS; ++term )
    {
        if( scrP->termsP[term] )
        {
            SDL_DestroyTexture(scrP->termsP[term]);
            scrP->termsP[term] = NULL;
        }
        if( !(cpuP->termsP[term] = calloc(PICTUREPIXELS, 1)) )
        {
            fprintf(stderr, "readdpy: out of memory.\n");
            return(false);
        }
        light = (scrP->fadeP->w[term] < MINWEIGHT) ? 0.0f : (scrP->fadeP->w[term] * 256.0f);
        for( v = 0; v < 256; ++v )
        {
            cpuP->decay[term][v] = (uint8_t)fadeModel(v, scrP->fadeP->n[term], scrP->fadeP->s[term]);
            cpuP->red[term][v] = (uint16_t)(((float)v * light * phosphorRgb[0]) + 0.5f);
            cpuP->green[term][v] = (uint16_t)(((float)v * light * phosphorRgb[1]) + 0.5f);
        }
    }

    if( !(cpuP->textureP = SDL_CreateTexture(scrP->rendererP, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, LOGICALSIZE, LOGICALSIZE)) )
    {
        fprintf(stderr, "readdpy: can't create the fade's texture, %s\n", SDL_GetError());
        return(false);
    }
    SDL_SetTextureBlendMode(cpuP->textureP, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(cpuP->textureP, SDL_SCALEMODE_LINEAR);

    // The fade starts from the picture read back, so a renderer that can't do that is found here.
    SDL_SetRenderTarget(scrP->rendererP, scrP->pictureP);
    SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
    SDL_RenderClear(scrP->rendererP);
    if( !readPicture(scrP) )
    {
        fprintf(stderr, "readdpy: can't read the picture back, %s\n", SDL_GetError());
        return(false);
    }
    SDL_SetRenderTarget(scrP->rendererP, NULL);
    scrP->idleFrames = (scrP->fadeP->life + 1);
    return(true);
}

// Reads the picture texture, which must be the current target, into the CPU fade's gray array.
// Returns false if the renderer can't read it back, the array is then unchanged.
static bool
readPicture(Screen *scrP)
{
SDL_Surface *surfaceP;
SDL_Surface *convertedP;
const uint32_t *rowP;
uint8_t *grayP;
bool ok;
int x;
int y;

    if( !(surfaceP = SDL_RenderReadPixels(scrP->rendererP, NULL)) )
    {
        return(false);
    }
    if( (surfaceP->format != SDL_PIXELFORMAT_ARGB8888) && (surfaceP->format != SDL_PIXELFORMAT_XRGB8888) )
    {
        convertedP = SDL_ConvertSurface(surfaceP, SDL_PIXELFORMAT_ARGB8888);
        SDL_DestroySurface(surfaceP);
        if( !(surfaceP = convertedP) )
        {
            return(false);
        }
    }

    ok = ((surfaceP->w == LOGICALSIZE) && (surfaceP->h == LOGICALSIZE));
    if( ok )
    {
        // The picture is gray, so any one color is its level.
        grayP = scrP->cpuFade.grayP;
        for( y = 0; y < LOGICALSIZE; ++y )
        {
            rowP = (const uint32_t *)((const uint8_t *)surfaceP->pixels + (y * surfaceP->pitch));
            for( x = 0; x < LOGICALSIZE; ++x )
            {
                *grayP++ = (uint8_t)(rowP[x] & 0xFF);
            }
        }
    }
    else
    {
        SDL_SetError("it is %d by %d", surfaceP->w, surfaceP->h);
    }
    SDL_DestroySurface(surfaceP);
    return(ok);
}

// Fades every term by one frame, lays the picture into them while it is live, and adds them up
// into the frame's pixels. The brighter of a term and the picture is kept, as maxMode keeps it.
static void
fadeOnCpu(Screen *scrP, bool live)
{
CpuFade *cpuP;
uint64_t lit;
uint64_t eight;
unsigned red;
unsigned green;
uint8_t v;
int term;
int i;
int j;

    cpuP = &scrP->cpuFade;
    for( i = 0; i < PICTUREPIXELS; i += 8 )
    {
        // Most of a picture is dark, so it is passed over eight pixels at a time.
        lit = 0;
        for( term = 0; term < FADETERMS; ++term )
        {
            memcpy(&eight, &cpuP->termsP[term][i], sizeof(eight));
            lit |= eight;
        }
        if( live )
        {
            memcpy(&eight, &cpuP->grayP[i], sizeof(eight));
            lit |= eight;
        }
        if( lit == 0 )
        {
            continue;
        }

        for( j = i; j < (i + 8); ++j )
        {
            red = 128;          // half of 256, to round
            green = 128;
            for( term = 0; term < FADETERMS; ++term )
            {
                v = cpuP->decay[term][cpuP->termsP[term][j]];
                if( live && (cpuP->grayP[j] > v) )
                {
                    v = cpuP->grayP[j];
                }
                cpuP->termsP[term][j] = v;
                red += cpuP->red[term][v];
                green += cpuP->green[term][v];
            }
            red >>= 8;
            green >>= 8;
            cpuP->pixelsP[j] = (0xFF000000u | (((red > 255) ? 255 : red) << 16)
                | (((green > 255) ? 255 : green) << 8));
        }
    }
}

// Clears every term to black, at the start and when a renderer drops its targets.
static void
clearTerms(Screen *scrP)
{
int term;

    for( term = 0; term < FADETERMS; ++term )
    {
        if( scrP->termsP[term] )
        {
            SDL_SetRenderTarget(scrP->rendererP, scrP->termsP[term]);
            SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
            SDL_RenderClear(scrP->rendererP);
        }
    }
    SDL_SetRenderTarget(scrP->rendererP, NULL);
    scrP->idleFrames = (scrP->fadeP->life + 1);
}

// Fades the current target by one frame of a term.
// A value v becomes round(v * n / 255) - s, at least 0.
// Returns false if the renderer refuses a blend mode.
static bool
fadeTerm(Screen *scrP, int term)
{
float k;
float s;

    k = ((float)scrP->fadeP->n[term] / 255.0f);
    if( !SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_MOD) )
    {
        return(false);
    }
    SDL_SetRenderDrawColorFloat(scrP->rendererP, k, k, k, 1.0f);
    SDL_RenderFillRect(scrP->rendererP, NULL);

    if( scrP->fadeP->s[term] > 0 )
    {
        s = ((float)scrP->fadeP->s[term] / 255.0f);
        if( !SDL_SetRenderDrawBlendMode(scrP->rendererP, scrP->subtractMode) )
        {
            return(false);
        }
        SDL_SetRenderDrawColorFloat(scrP->rendererP, s, s, s, 1.0f);
        SDL_RenderFillRect(scrP->rendererP, NULL);
    }
    return(true);
}

// Returns what fadeTerm() does to one 8-bit value with factor n/255 and subtraction s/255.
static int
fadeModel(int v, int n, int s)
{
    v = ((((2 * v * n) + 255) / 510) - s);
    return( (v < 0) ? 0 : v );
}

// Reads the red value of pixel (0, 0) of the current target into *valueP.
// Returns false if the renderer can't read it back.
static bool
readTargetPixel(Screen *scrP, int *valueP)
{
SDL_Rect rect;
SDL_Surface *surfaceP;
Uint8 r, g, b, a;
bool ok;

    rect.x = 0;
    rect.y = 0;
    rect.w = 1;
    rect.h = 1;
    if( !(surfaceP = SDL_RenderReadPixels(scrP->rendererP, &rect)) )
    {
        *valueP = -1;
        return(false);
    }
    ok = SDL_ReadSurfacePixel(surfaceP, 0, 0, &r, &g, &b, &a);
    SDL_DestroySurface(surfaceP);
    *valueP = (ok) ? (int)r : -1;
    return(ok);
}

// Draws a pass into the picture texture, gray at each brightness's level, the brighter of two
// on one pixel kept where the renderer can.
// Screen units run -511 to +511 with +Y up.
// The texture's pixels run 0 to LOGICALSIZE - 1 with +Y down, the border included.
static void
drawPicture(Screen *scrP, const Picture *picP)
{
const Prim *primP;
float level;
int bright;
int outW;
int outH;
int i;

    // The beam's width follows the window.
    // A texture pixel is LOGICALSIZE / side of a window pixel, so a 528-pixel window needs a beam
    // three texture pixels wide.
    // The width is rounded up to a whole pixel, or strokes would differ in width by their places.
    scrP->beam = BEAMMIN;
    if( SDL_GetRenderOutputSize(scrP->rendererP, &outW, &outH) && (outW > 0) && (outH > 0) )
    {
        scrP->beam = ceilf((BEAMPIXELS * (float)LOGICALSIZE) / (float)((outW < outH) ? outW : outH));
        if( scrP->beam < BEAMMIN )
        {
            scrP->beam = BEAMMIN;
        }
    }

    SDL_SetRenderTarget(scrP->rendererP, scrP->pictureP);
    SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
    SDL_RenderClear(scrP->rendererP);
    SDL_SetRenderDrawBlendMode(scrP->rendererP, (scrP->gpuFade) ? scrP->maxMode : SDL_BLENDMODE_NONE);

    // One brightness at a time, so the draw color changes three times a pass.
    for( bright = 1; bright <= 3; ++bright )
    {
        level = scrP->levels[bright];
        SDL_SetRenderDrawColorFloat(scrP->rendererP, level, level, level, 1.0f);
        for( i = 0; i < picP->count; ++i )
        {
            primP = &picP->primsP[i];
            if( primP->bright != bright )
            {
                continue;
            }

            switch( primP->type )
            {
            case MSGPOINT:
                drawSpot(scrP, ((float)primP->x0 + CENTER), (CENTER - (float)primP->y0));
                break;

            case MSGVECTOR:
                drawStroke(scrP, ((float)primP->x0 + CENTER), (CENTER - (float)primP->y0),
                    ((float)primP->x1 + CENTER), (CENTER - (float)primP->y1), scrP->beam);
                break;

            case MSGCHAR:
                drawCharacter(scrP, primP);
                break;
            }
        }
    }

    if( !scrP->gpuFade )
    {
        readPicture(scrP);
    }
    SDL_SetRenderTarget(scrP->rendererP, NULL);
}

// Draws a spot five pixels across at a texture pixel, so a point survives the window's scaling,
// or a square the beam's width across when the beam is wider.
static void
drawSpot(Screen *scrP, float x, float y)
{
SDL_FPoint dots[5];
SDL_FRect spot;

    dots[0].x = x;
    dots[0].y = y;
    dots[1].x = (x - 1.0f);
    dots[1].y = y;
    dots[2].x = (x + 1.0f);
    dots[2].y = y;
    dots[3].x = x;
    dots[3].y = (y - 1.0f);
    dots[4].x = x;
    dots[4].y = (y + 1.0f);
    SDL_RenderPoints(scrP->rendererP, dots, 5);
    if( scrP->beam > 3.0f )
    {
        spot.w = scrP->beam;
        spot.h = scrP->beam;
        spot.x = (x - (scrP->beam / 2.0f));
        spot.y = (y - (scrP->beam / 2.0f));
        SDL_RenderFillRect(scrP->rendererP, &spot);
    }
}

// Draws a stroke from x0, y0 to x1, y1 in texture pixels, width whole pixels wide.
// It is parallel lines a pixel apart, and a square of that width at each end, so strokes
// that meet at an angle leave no notch.
static void
drawStroke(Screen *scrP, float x0, float y0, float x1, float y1, float width)
{
SDL_FRect end;
bool flat;
int n;
int i;

    n = (int)width;
    if( n <= 1 )
    {
        SDL_RenderLine(scrP->rendererP, x0, y0, x1, y1);
        return;
    }

    x0 = firstPixel(x0, width);
    y0 = firstPixel(y0, width);
    x1 = firstPixel(x1, width);
    y1 = firstPixel(y1, width);
    flat = (fabsf(x1 - x0) >= fabsf(y1 - y0));  // a flatter stroke is widened across Y
    for( i = 0; i < n; ++i )
    {
        if( flat )
        {
            SDL_RenderLine(scrP->rendererP, x0, (y0 + (float)i), x1, (y1 + (float)i));
        }
        else
        {
            SDL_RenderLine(scrP->rendererP, (x0 + (float)i), y0, (x1 + (float)i), y1);
        }
    }

    end.w = width;
    end.h = width;
    end.x = x0;
    end.y = y0;
    SDL_RenderFillRect(scrP->rendererP, &end);
    end.x = x1;
    end.y = y1;
    SDL_RenderFillRect(scrP->rendererP, &end);
}

// Returns the first of the width whole texture pixels centered on a place.
static float
firstPixel(float place, float width)
{
    return( floorf((place - ((width - 1.0f) / 2.0f)) + 0.5f) );
}

// Draws a character by its strokes from readglyphs.h, from its place, the lower left corner of
// its cell on the base line. Each unblanked run of strokes is one polyline. An unblanked stroke
// that does not move is a dot, the period's and the colon's. The beam dwelt there, so the dot
// is drawn as a square twice the stroke's width, or a grid step of the character's size if that
// is more, which keeps a lone dot, such as a prompt, easy to see.
// The strokes are the beam's width wide, or less where that would close the gap between two
// strokes two grid steps apart, as in size 1's m.
static void
drawCharacter(Screen *scrP, const Prim *primP)
{
const unsigned char *sP;
SDL_FRect dot;
float width;
int64_t px, py;
int unit;
int run;
int n;

    sP = readGlyphs[primP->upper][primP->code];
    unit = readUnit16[primP->size];
    width = floorf(((2.0f * (float)unit) / 16.0f) - 1.0f);
    if( width > scrP->beam )
    {
        width = scrP->beam;
    }
    px = ((int64_t)primP->x0 * 16);
    py = ((int64_t)primP->y0 * 16);
    run = 0;
    for( n = 0; (n < READ_GLYPH_MAX) && (sP[n] != READ_STROKE_END); ++n )
    {
        if( (sP[n] & READ_STROKE_Z) && (READ_STROKE_DX(sP[n]) == 0) && (READ_STROKE_DY(sP[n]) == 0) )
        {
            dot.w = (2.0f * width);
            if( dot.w < ((float)unit / 16.0f) )
            {
                dot.w = ((float)unit / 16.0f);
            }
            if( dot.w < 3.0f )
            {
                dot.w = 3.0f;
            }
            dot.w = ceilf(dot.w);
            dot.h = dot.w;
            dot.x = firstPixel((((float)px / 16.0f) + CENTER), dot.w);
            dot.y = firstPixel((CENTER - ((float)py / 16.0f)), dot.h);
            SDL_RenderFillRect(scrP->rendererP, &dot);
        }
        else if( sP[n] & READ_STROKE_Z )
        {
            if( run == 0 )
            {
                scrP->runP[0].x = (((float)px / 16.0f) + CENTER);
                scrP->runP[0].y = (CENTER - ((float)py / 16.0f));
                run = 1;
            }
            px += (READ_STROKE_DX(sP[n]) * unit);
            py += (READ_STROKE_DY(sP[n]) * unit);
            scrP->runP[run].x = (((float)px / 16.0f) + CENTER);
            scrP->runP[run].y = (CENTER - ((float)py / 16.0f));
            ++run;
        }
        else
        {
            drawRun(scrP, run, width);
            run = 0;
            px += (READ_STROKE_DX(sP[n]) * unit);
            py += (READ_STROKE_DY(sP[n]) * unit);
        }
    }
    drawRun(scrP, run, width);
}

// Draws a character's unblanked run of strokes, the points in runP, width whole pixels wide.
// A run of fewer than two points draws nothing.
static void
drawRun(Screen *scrP, int run, float width)
{
int i;

    if( run < 2 )
    {
        return;
    }
    if( width <= 1.0f )
    {
        SDL_RenderLines(scrP->rendererP, scrP->runP, run);
        return;
    }
    for( i = 1; i < run; ++i )
    {
        drawStroke(scrP, scrP->runP[i - 1].x, scrP->runP[i - 1].y, scrP->runP[i].x, scrP->runP[i].y,
            width);
    }
}

// Draws one frame. A new pass is drawn into the picture texture first. While passes keep
// coming the picture is laid into every fade term each frame, and when they stop it fades as
// the phosphor would. Once it has faded to black no frame is drawn until the next pass.
static void
renderFrame(ReadDpy *rdP)
{
Screen *scrP;
uint64_t passNs;
bool live;
int term;

    scrP = &rdP->screen;
    SDL_LockMutex(rdP->link.lockP);
    if( rdP->link.readyNew )
    {
        drawPicture(scrP, &rdP->link.ready);
        rdP->link.readyNew = false;
    }
    passNs = rdP->link.passNs;
    SDL_UnlockMutex(rdP->link.lockP);
    live = ((passNs != 0) && ((SDL_GetTicksNS() - passNs) < HOLDNS));

    if( live )
    {
        scrP->idleFrames = 0;
    }
    else if( (scrP->idleFrames > scrP->fadeP->life) && !rdP->script.shotPath[0] )
    {
        return;
    }
    else
    {
        ++scrP->idleFrames;
    }

    if( scrP->gpuFade )
    {
        for( term = 0; term < FADETERMS; ++term )
        {
            if( scrP->fadeP->w[term] < MINWEIGHT )
            {
                continue;
            }
            SDL_SetRenderTarget(scrP->rendererP, scrP->termsP[term]);
            fadeTerm(scrP, term);
            if( live )
            {
                SDL_RenderTexture(scrP->rendererP, scrP->pictureP, NULL, NULL);
            }
        }
        SDL_SetRenderTarget(scrP->rendererP, NULL);
    }
    else
    {
        fadeOnCpu(scrP, live);
        SDL_UpdateTexture(scrP->cpuFade.textureP, NULL, scrP->cpuFade.pixelsP,
            (LOGICALSIZE * (int)sizeof(uint32_t)));
    }

    SDL_SetRenderDrawBlendMode(scrP->rendererP, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(scrP->rendererP, 0, 0, 0, 255);
    SDL_RenderClear(scrP->rendererP);
    if( scrP->gpuFade )
    {
        for( term = 0; term < FADETERMS; ++term )
        {
            if( scrP->fadeP->w[term] >= MINWEIGHT )
            {
                SDL_RenderTexture(scrP->rendererP, scrP->termsP[term], NULL, NULL);
            }
        }
    }
    else
    {
        SDL_RenderTexture(scrP->rendererP, scrP->cpuFade.textureP, NULL, NULL);
    }

    if( rdP->script.shotPath[0] )
    {
        saveShot(rdP);
    }
    SDL_RenderPresent(scrP->rendererP);
}

// Saves the frame just drawn as a BMP, for -T's shot.
static void
saveShot(ReadDpy *rdP)
{
SDL_Surface *surfaceP;

    if( !(surfaceP = SDL_RenderReadPixels(rdP->screen.rendererP, NULL)) )
    {
        fprintf(stderr, "readdpy: script line %d, can't read the window, %s\n", rdP->script.line,
            SDL_GetError());
    }
    else
    {
        if( !SDL_SaveBMP(surfaceP, rdP->script.shotPath) )
        {
            fprintf(stderr, "readdpy: script line %d, can't save %s, %s\n", rdP->script.line,
                rdP->script.shotPath, SDL_GetError());
        }
        SDL_DestroySurface(surfaceP);
    }
    rdP->script.shotPath[0] = '\0';
}

// Handles one window event.
static void
handleEvent(ReadDpy *rdP, const SDL_Event *eventP)
{
SDL_Event converted;

    switch( eventP->type )
    {
    case SDL_EVENT_QUIT:
        rdP->quit = true;
        break;

    case SDL_EVENT_KEY_DOWN:
        handleKey(rdP, &eventP->key);
        break;

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        converted = *eventP;
        SDL_ConvertEventToRenderCoordinates(rdP->screen.rendererP, &converted);
        if( converted.button.button == SDL_BUTTON_LEFT )
        {
            rdP->input.penAtScreen = (eventP->type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            penFromEvent(rdP, converted.button.x, converted.button.y);
            sendPen(rdP);
        }
        else if( converted.button.button == SDL_BUTTON_RIGHT )
        {
            rdP->input.penSwitch = (eventP->type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            sendPen(rdP);
        }
        break;

    case SDL_EVENT_MOUSE_MOTION:
        if( rdP->input.penAtScreen )
        {
            converted = *eventP;
            SDL_ConvertEventToRenderCoordinates(rdP->screen.rendererP, &converted);
            penFromEvent(rdP, converted.motion.x, converted.motion.y);
            sendPen(rdP);
        }
        break;

    case SDL_EVENT_RENDER_TARGETS_RESET:
        // Direct3D can drop the targets' contents, on a fullscreen toggle for one.
        if( rdP->screen.gpuFade )
        {
            clearTerms(&rdP->screen);
        }
        SDL_LockMutex(rdP->link.lockP);
        rdP->link.readyNew = true;
        SDL_UnlockMutex(rdP->link.lockP);
        break;
    }
}

// Handles a key. Ctrl with a key works the window. The rest type on the console, with the
// left and right Alt keys as the two switches beside the keyboard (p28).
static void
handleKey(ReadDpy *rdP, const SDL_KeyboardEvent *keyP)
{
SDL_Keycode key;
int code;
int fn;

    // A Philco key typed once, as its solenoid lock allowed (p31).
    if( keyP->repeat )
    {
        return;
    }

    if( keyP->mod & SDL_KMOD_CTRL )
    {
        switch( keyP->scancode )
        {
        case SDL_SCANCODE_Q:
            rdP->quit = true;
            break;

        case SDL_SCANCODE_F:
            rdP->screen.fullscreen = !rdP->screen.fullscreen;
            SDL_SetWindowFullscreen(rdP->screen.windowP, rdP->screen.fullscreen);
            break;

        case SDL_SCANCODE_B:
            rdP->screen.border = !rdP->screen.border;
            SDL_SetWindowBordered(rdP->screen.windowP, rdP->screen.border);
            break;

        default:
            break;
        }
        return;
    }

    code = CODENONE;
    switch( keyP->scancode )
    {
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        code = CODERETURN;
        break;

    case SDL_SCANCODE_TAB:
        code = CODETAB;
        break;

    case SDL_SCANCODE_ESCAPE:
        code = CODECALL;
        break;

    case SDL_SCANCODE_BACKSPACE:
        code = CODEBACKSPACE;
        break;

    case SDL_SCANCODE_SPACE:
        code = CODESPACE;
        break;

    default:
        if( (keyP->scancode >= SDL_SCANCODE_F1) && (keyP->scancode <= SDL_SCANCODE_F12) )
        {
            fn = (int)(keyP->scancode - SDL_SCANCODE_F1);
            code = specialKeys[(keyP->mod & SDL_KMOD_SHIFT) ? 1 : 0][fn].code;
        }
        else
        {
            // The character the host's keyboard layout gives the key with its shift, Alt aside.
            key = SDL_GetKeyFromScancode(keyP->scancode, (keyP->mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS)), false);
            if( key < 128 )
            {
                code = asciiCodes[key];
            }
        }
        break;
    }

    if( code != CODENONE )
    {
        sendKey(rdP, code, keyP->mod);
    }
}

// Sends a key with the switches held. A character of the case the console is not in is sent
// after its case key, as a typist presses it, since the case codes are separate keys (table 5-1).
// The first character with a case always sends its case key, the console's case being
// unknown until then.
static void
sendKey(ReadDpy *rdP, int code, SDL_Keymod mod)
{
int32_t w[4];
int wantCase;

    w[0] = MSGKEY;
    if( (code != CODESPACE) && (code != CODETAB) && (code != CODERETURN) && (code != CODECALL)
        && (code != CODEBACKSPACE) )
    {
        wantCase = (code & UPPER) ? CODEUPPER : CODELOWER;
        if( wantCase != rdP->input.lastCase )
        {
            w[1] = wantCase;
            w[2] = 0;
            w[3] = 0;
            sendWords(&rdP->link, w, 4);
            rdP->input.lastCase = wantCase;
        }
    }

    w[1] = (code & 077);
    w[2] = (mod & SDL_KMOD_LALT) ? 1 : 0;
    w[3] = (mod & SDL_KMOD_RALT) ? 1 : 0;
    sendWords(&rdP->link, w, 4);
}

// Sends the pen's place and state.
static void
sendPen(ReadDpy *rdP)
{
int32_t w[5];

    w[0] = MSGPEN;
    w[1] = rdP->input.penX;
    w[2] = rdP->input.penY;
    w[3] = ((rdP->input.penAtScreen ? PENATSCREEN : 0) | (rdP->input.penSwitch ? PENSWITCH : 0));
    w[4] = rdP->input.aperture;
    sendWords(&rdP->link, w, 5);
}

// Sets the pen's place from a point in the texture's pixels, +Y down, as screen units from
// -511 to +511, +Y up.
// A point in the border is the nearest place on the screen.
static void
penFromEvent(ReadDpy *rdP, float wx, float wy)
{
int x, y;

    x = ((int)floorf(wx) - (int)CENTER);
    y = ((int)CENTER - (int)floorf(wy));
    rdP->input.penX = (x < -511) ? -511 : ((x > 511) ? 511 : x);
    rdP->input.penY = (y < -511) ? -511 : ((y > 511) ? 511 : y);
}

// Runs the test script's lines that are due, up to its next wait.
static void
runScript(ReadDpy *rdP)
{
char line[1100];
uint64_t passes;

    while( rdP->script.fileP && !rdP->quit && (SDL_GetTicksNS() >= rdP->script.resumeNs) )
    {
        if( rdP->script.waitPasses )
        {
            SDL_LockMutex(rdP->link.lockP);
            passes = rdP->link.passes;
            SDL_UnlockMutex(rdP->link.lockP);
            if( passes < rdP->script.waitPasses )
            {
                break;
            }
            rdP->script.waitPasses = 0;
        }

        if( !fgets(line, sizeof(line), rdP->script.fileP) )
        {
            fclose(rdP->script.fileP);
            rdP->script.fileP = NULL;
            break;
        }
        ++rdP->script.line;
        if( !scriptLine(rdP, line) )
        {
            fprintf(stderr, "readdpy: script line %d not understood: %s", rdP->script.line, line);
            rdP->quit = true;
        }
    }
}

// Carries out one script line.
// Returns false if the line is not understood.
static bool
scriptLine(ReadDpy *rdP, char *lineP)
{
SDL_Event event;
SDL_Scancode scancode;
char *wordP;
char *argP;
int a, b;

    if( !(wordP = strtok(lineP, " \t\r\n")) || (wordP[0] == '#') )
    {
        return(true);
    }

    if( !strcmp(wordP, "wait") && (argP = strtok(NULL, " \t\r\n")) )
    {
        rdP->script.resumeNs = (SDL_GetTicksNS() + ((uint64_t)atoi(argP) * 1000000ULL));
        return(true);
    }

    if( !strcmp(wordP, "passes") && (argP = strtok(NULL, " \t\r\n")) )
    {
        rdP->script.waitPasses = (uint64_t)atoi(argP);
        return(true);
    }

    if( !strcmp(wordP, "key") && (argP = strtok(NULL, " \t\r\n")) )
    {
        if( (scancode = SDL_GetScancodeFromName(argP)) == SDL_SCANCODE_UNKNOWN )
        {
            return(false);
        }
        memset(&event, 0, sizeof(event));
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = scancode;
        event.key.down = true;
        while( (argP = strtok(NULL, " \t\r\n")) )
        {
            if( !strcmp(argP, "shift") )
            {
                event.key.mod |= SDL_KMOD_LSHIFT;
            }
            else if( !strcmp(argP, "lalt") )
            {
                event.key.mod |= SDL_KMOD_LALT;
            }
            else if( !strcmp(argP, "ralt") )
            {
                event.key.mod |= SDL_KMOD_RALT;
            }
            else if( !strcmp(argP, "ctrl") )
            {
                event.key.mod |= SDL_KMOD_LCTRL;
            }
            else
            {
                return(false);
            }
        }
        event.key.key = SDL_GetKeyFromScancode(scancode, event.key.mod, true);
        event.key.windowID = SDL_GetWindowID(rdP->screen.windowP);
        SDL_PushEvent(&event);
        return(true);
    }

    if( (!strcmp(wordP, "pen") || !strcmp(wordP, "move")) && (argP = strtok(NULL, " \t\r\n")) )
    {
        a = atoi(argP);
        if( !(argP = strtok(NULL, " \t\r\n")) )
        {
            return(false);
        }
        b = atoi(argP);
        pushMouse(rdP, (!strcmp(wordP, "pen")) ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_MOTION,
            SDL_BUTTON_LEFT, a, b);
        return(true);
    }

    if( !strcmp(wordP, "penup") )
    {
        pushMouse(rdP, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 0, 0);
        return(true);
    }

    if( !strcmp(wordP, "switch") && (argP = strtok(NULL, " \t\r\n")) )
    {
        pushMouse(rdP, (!strcmp(argP, "on")) ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP,
            SDL_BUTTON_RIGHT, 0, 0);
        return(true);
    }

    if( !strcmp(wordP, "shot") && (argP = strtok(NULL, "\r\n")) )
    {
        snprintf(rdP->script.shotPath, sizeof(rdP->script.shotPath), "%s", argP);
        // The shot is taken when the next frame is drawn, so the script waits for it.
        rdP->script.resumeNs = (SDL_GetTicksNS() + (2 * FRAMENS));
        return(true);
    }

    if( !strcmp(wordP, "quit") )
    {
        rdP->quit = true;
        return(true);
    }

    return(false);
}

// Pushes a mouse event at a place in screen units, as the window would report it.
static void
pushMouse(ReadDpy *rdP, Uint32 type, Uint8 button, int sx, int sy)
{
SDL_Event event;
float wx, wy;

    SDL_RenderCoordinatesToWindow(rdP->screen.rendererP, ((float)sx + CENTER), (CENTER - (float)sy), &wx, &wy);
    memset(&event, 0, sizeof(event));
    event.type = type;
    if( type == SDL_EVENT_MOUSE_MOTION )
    {
        event.motion.windowID = SDL_GetWindowID(rdP->screen.windowP);
        event.motion.x = wx;
        event.motion.y = wy;
    }
    else
    {
        event.button.windowID = SDL_GetWindowID(rdP->screen.windowP);
        event.button.button = button;
        event.button.down = (type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        event.button.clicks = 1;
        event.button.x = wx;
        event.button.y = wy;
    }
    SDL_PushEvent(&event);
}

// Prints the keyboard's map, -k.
static void
printKeys(void)
{
int shift;
int fn;
const SpecialKey *kP;

    printf("Letters, digits, space and the punctuation below type as on a teletype.\n");
    printf("  * times sign   _ left arrow   . center dot   ^ up arrow   ~ similar   ` open quote\n");
    printf("Return the carriage return, Tab the tab, Esc the CALL key, Backspace the backspace.\n");
    printf("Left Alt and right Alt, held with a key, are the left and right switches.\n");
    printf("The characters ASCII lacks:\n");
    for( shift = 0; shift < 2; ++shift )
    {
        for( fn = 0; fn < 12; ++fn )
        {
            kP = &specialKeys[shift][fn];
            if( kP->nameP[0] )
            {
                printf("  %sF%-2d  %s %02o  %-22s @%s\n", (shift) ? "Shift " : "      ", (fn + 1),
                    (kP->code & UPPER) ? "upper" : "lower", (kP->code & 077), kP->whatP, kP->nameP);
            }
            else
            {
                printf("  %sF%-2d  %s %02o  %s\n", (shift) ? "Shift " : "      ", (fn + 1),
                    (kP->code & UPPER) ? "upper" : "lower", (kP->code & 077), kP->whatP);
            }
        }
    }
    printf("Ctrl F full screen, Ctrl B border, Ctrl Q quit.\n");
}

// Asks the main loop to end, on SIGINT and SIGTERM.
static void
onSignal(int sig)
{
    (void)sig;
    interrupted = 1;
}

// Prints the usage text on stderr.
static void
usage(void)
{
    fprintf(stderr, "Usage: readdpy -c console [-h host] [-p port] [-a aperture] [-s size] [-t tail] [-n] [-k]\n");
    fprintf(stderr, "               [-r renderer] [-T script]\n");
    fprintf(stderr, "-c console, the Philco console to show, 1 to %d\n", CONSOLES);
    fprintf(stderr, "-h host, the emulator's host, default %s\n", DEFAULTHOST);
    fprintf(stderr, "-p port, the emulator's philcoport, default %d\n", DEFAULTPORT);
    fprintf(stderr, "-a aperture, the light pen's aperture in screen units, 1 to 511, default %d\n",
        DEFAULTAPERTURE);
    fprintf(stderr, "-s size, the window's width and height in pixels, default %d\n", DEFAULTSIZE);
    fprintf(stderr, "-t tail, seconds until the phosphor fades to black, 0.8 to 2.7, default %.1f\n",
        DEFAULTTAIL);
    fprintf(stderr, "-n, no window border\n");
    fprintf(stderr, "-k, prints the keyboard's map and exits\n");
    fprintf(stderr, "-r renderer, the SDL renderer, opengl, opengles2, software, vulkan, gpu or auto,\n");
    fprintf(stderr, "   default auto, the first of opengl, opengles2 and software that opens\n");
    fprintf(stderr, "-T script, replays a test script of keys, pen moves and screenshots\n");
}
