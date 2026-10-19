#include "minunit.h"
#include "period_ring.h"

static void test_basic_fifo_order(void)
{
    period_ring_t r; ring_init(&r);
    uint32_t v = 0;
    CHECK(!ring_pop(&r, &v));
    CHECK_EQ(ring_count(&r), 0); CHECK_EQ(ring_free(&r), STEP_RING_SIZE);
    for (uint32_t i = 0; i < 10; i++) { CHECK(ring_push(&r, 100 + i)); }
    CHECK_EQ(ring_count(&r), 10);
    for (uint32_t i = 0; i < 10; i++) { CHECK(ring_pop(&r, &v)); CHECK_EQ(v, 100 + i); }
    CHECK(!ring_pop(&r, &v));
}

static void test_full_and_wrap(void)
{
    period_ring_t r; ring_init(&r);
    for (uint32_t i = 0; i < STEP_RING_SIZE; i++) { CHECK(ring_push(&r, i)); }
    CHECK(!ring_push(&r, 999));                              /* cheio: recusa, sem sobrescrever */
    CHECK_EQ(ring_free(&r), 0);
    uint32_t v;
    CHECK(ring_pop(&r, &v)); CHECK_EQ(v, 0);
    CHECK(ring_push(&r, 777));
    /* muitas voltas: a ordem se mantém e os índices passam de 2^32 sem problema */
    r.head = 0xFFFFFFF0u; r.tail = 0xFFFFFFF0u;
    uint32_t next_in = 0, next_out = 0;
    for (int round = 0; round < 1000; round++) {
        for (int k = 0; k < 37; k++) { CHECK(ring_push(&r, next_in++)); }
        for (int k = 0; k < 37; k++) { CHECK(ring_pop(&r, &v)); CHECK_EQ(v, next_out++); }
    }
    CHECK_EQ(ring_count(&r), 0);
    for (uint32_t i = 0; i < 5; i++) { (void)ring_push(&r, i); }
    ring_clear(&r);
    CHECK_EQ(ring_count(&r), 0); CHECK(!ring_pop(&r, &v));
}

int main(void)
{
    RUN(test_basic_fifo_order);
    RUN(test_full_and_wrap);
    MU_DONE();
}
