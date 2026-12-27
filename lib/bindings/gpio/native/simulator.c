/* Portable in-memory controller for the 1.x API. */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>

#define MAX_PINS 64

/* Pin modes */
#define GPIO_INPUT  0
#define GPIO_OUTPUT 1

/* Pin states */
typedef struct {
    int exported;
    int direction;  /* 0=input, 1=output */
    int value;      /* 0 or 1 */
    int pull;       /* 0=none, 1=up, 2=down */
} PinState;

typedef struct {
    PinState pins[MAX_PINS];
} GpioController;

void *xgpio_init(void) {
    return calloc(1, sizeof(GpioController));
}

void xgpio_cleanup(void *handle) {
    GpioController *gc = (GpioController *)handle;
    if (gc) free(gc);
}

bool xgpio_export(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    gc->pins[pin].exported = 1;
    gc->pins[pin].pull = 0;
    gc->pins[pin].value = 0;
    gc->pins[pin].direction = GPIO_INPUT;
    return 1;
}

bool xgpio_unexport(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    gc->pins[pin].exported = 0;
    return 1;
}

bool xgpio_set_direction(void *handle, int64_t pin, int64_t dir) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    if (!gc->pins[pin].exported || (dir != GPIO_INPUT && dir != GPIO_OUTPUT)) return 0;
    gc->pins[pin].direction = (int)dir;
    return 1;
}

int64_t xgpio_get_direction(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return -1;
    if (!gc->pins[pin].exported) return -1;
    return gc->pins[pin].direction;
}

bool xgpio_write(void *handle, int64_t pin, int64_t value) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    if (!gc->pins[pin].exported) return 0;
    if (gc->pins[pin].direction != GPIO_OUTPUT) return 0;
    gc->pins[pin].value = value ? 1 : 0;
    return 1;
}

int64_t xgpio_read(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return -1;
    if (!gc->pins[pin].exported) return -1;
    /* For input pins with pull-up, default high */
    if (gc->pins[pin].direction == GPIO_INPUT && gc->pins[pin].pull == 1)
        return 1;
    if (gc->pins[pin].direction == GPIO_INPUT && gc->pins[pin].pull == 2)
        return 0;
    return gc->pins[pin].value;
}

bool xgpio_set_pull(void *handle, int64_t pin, int64_t pull) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    if (!gc->pins[pin].exported || pull < 0 || pull > 2) return 0;
    gc->pins[pin].pull = (int)pull;
    return 1;
}

bool xgpio_is_exported(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    return gc->pins[pin].exported;
}

/* Toggle output pin */
int64_t xgpio_toggle(void *handle, int64_t pin) {
    GpioController *gc = (GpioController *)handle;
    if (!gc || pin < 0 || pin >= MAX_PINS) return 0;
    if (!gc->pins[pin].exported) return 0;
    if (gc->pins[pin].direction != GPIO_OUTPUT) return 0;
    gc->pins[pin].value = !gc->pins[pin].value;
    return gc->pins[pin].value;
}
