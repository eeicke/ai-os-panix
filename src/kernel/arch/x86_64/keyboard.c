#include "keyboard.h"
#include "io.h"
#include "irq.h"

#define DATA 0x60
#define STATUS 0x64
#define COMMAND 0x64
#define OUTPUT_FULL 1
#define INPUT_FULL 2
#define AUX_DATA 0x20
#define QUEUE_SIZE 128

// IRQ1 produces characters, the foreground console consumes them.
static char queue[QUEUE_SIZE];
static unsigned head, tail;

char keyboard_read(void)
{
    unsigned index = __atomic_load_n(&tail, __ATOMIC_RELAXED);
    if (index == __atomic_load_n(&head, __ATOMIC_ACQUIRE))
        return 0;
    char ch = queue[index];
    __atomic_store_n(&tail, (index + 1) % QUEUE_SIZE, __ATOMIC_RELEASE);
    return ch;
}

static void enqueue(char ch)
{
    unsigned index = __atomic_load_n(&head, __ATOMIC_RELAXED);
    unsigned next = (index + 1) % QUEUE_SIZE;
    if (next == __atomic_load_n(&tail, __ATOMIC_ACQUIRE))
        return; // Drop the newest character on overflow.
    queue[index] = ch;
    __atomic_store_n(&head, next, __ATOMIC_RELEASE);
}

// US keyboard, controller-translated scan code set 1.
static char decode(uint8_t code)
{
    static const char plain[] =
        "\0\033" "1234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
    static const char shifted[] =
        "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
    _Static_assert(sizeof(plain) == sizeof(shifted), "Mismatched scan code tables");
    static bool left, right, caps, caps_down, extended;
    static unsigned skip;

    if (skip) {
        --skip;
        return 0;
    }
    if (code == 0xe1) {
        skip = 5; // Pause
        return 0;
    }
    if (code == 0xe0) {
        extended = true;
        return 0;
    }
    if (extended) {
        extended = false;
        return code == 0x1c ? '\n' : code == 0x35 ? '/' : 0;
    }
    bool down = !(code & 0x80);
    unsigned key = code & 0x7f;
    if (key == 0x2a)
        left = down;
    if (key == 0x36)
        right = down;
    if (key == 0x3a) {
        if (down && !caps_down)
            caps = !caps;
        caps_down = down;
    }
    if (!down || key >= sizeof(plain) - 1)
        return 0;
    bool shift = left || right;
    if (caps && plain[key] >= 'a' && plain[key] <= 'z')
        shift = !shift;
    return shift ? shifted[key] : plain[key];
}

static void keyboard_irq(unsigned line)
{
    (void)line;
    uint8_t status = inb(STATUS);
    if (!(status & OUTPUT_FULL) || (status & AUX_DATA))
        return;
    uint8_t code = inb(DATA);
    if (status & 0xc0) // Controller timeout or parity error.
        return;
    char ch = decode(code);
    if (ch)
        enqueue(ch);
}

static bool send_byte(uint16_t port, uint8_t byte)
{
    for (unsigned i = 0; i < 100000; ++i) {
        if (!(inb(STATUS) & INPUT_FULL)) {
            outb(port, byte);
            return true;
        }
    }
    return false;
}

static bool receive_byte(uint8_t *byte)
{
    for (unsigned i = 0; i < 100000; ++i) {
        if (inb(STATUS) & OUTPUT_FULL) {
            *byte = inb(DATA);
            return true;
        }
    }
    return false;
}

bool keyboard_init(void)
{
    // Disable the first port and discard stale firmware keystrokes.
    if (!send_byte(COMMAND, 0xad))
        return false;
    for (unsigned i = 0; i < 32 && (inb(STATUS) & OUTPUT_FULL); ++i)
        inb(DATA);

    uint8_t config, ack;
    if (!send_byte(COMMAND, 0x20) || !receive_byte(&config))
        return false;
    config |= 0x41; // Enable translation and IRQ1.
    if (!send_byte(COMMAND, 0x60) || !send_byte(DATA, config) ||
        !send_byte(COMMAND, 0xae) || !send_byte(DATA, 0xf4) ||
        !receive_byte(&ack) || ack != 0xfa)
        return false;
    return irq_register(1, keyboard_irq) && irq_unmask(1);
}
