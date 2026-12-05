#ifndef TASK_INTERNAL_H
#define TASK_INTERNAL_H

#define TASK_PRIO_DEF 1

// Prioritized FreeRTOS task levels:
// Matrix scanner runs at highest priority to minimize latency and contact bounce jitter.
// Keyboard logic processes queued events ahead of cosmetic background rendering.
// RGB runs as a background task.
#define TASK_PRIO_RGB 1
#define TASK_PRIO_KEYBOARD 2
#define TASK_PRIO_USBD 2
#ifndef TASK_PRIO_MATRIX
#define TASK_PRIO_MATRIX 3
#endif

// Tailored task stack sizes (in words, 1 word = 4 bytes on 32-bit Cortex-M)
#define TASK_STACK_MATRIX 256
#define TASK_STACK_KEYBOARD 384
#define TASK_STACK_RGB 256

// Sane queue sizes (saving RAM while preventing dropped keys)
#ifndef QUEUE_DEF_SIZE
#define QUEUE_DEF_SIZE 16
#endif

#endif // TASK_INTERNAL_H
