/*
 * Pruebas de escritorio del detector de caídas (sin ESP-IDF).
 * Señales sintéticas a 50 Hz, misma frecuencia que el QMI8658 en el firmware.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "axt_falldet.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        g_checks++;                                                             \
        if (!(cond)) {                                                          \
            g_failures++;                                                       \
            printf("  FALLO %s:%d: %s\n", __FILE__, __LINE__, msg);             \
        }                                                                       \
    } while (0)

#define STEP_MS 20
#define GRAVITY 1000

typedef struct {
    axt_fall_detector_t det;
    uint32_t t;
    axt_fall_result_t last;
    int events;
} sim_t;

static void sim_init(sim_t *s)
{
    axt_fall_config_t cfg = axt_fall_default_config();
    axt_fall_init(&s->det, &cfg);
    s->t = 0;
    s->last = AXT_FALL_NADA;
    s->events = 0;
}

static axt_fall_result_t feed(sim_t *s, int32_t x, int32_t y, int32_t z, float gx, float gy, float gz)
{
    s->t += STEP_MS;
    axt_fall_result_t r = axt_fall_process_gyro(&s->det, x, y, z, gx, gy, gz, s->t);
    if (r != AXT_FALL_NADA) s->last = r;   /* conserva el último veredicto */
    if (r == AXT_FALL_CAIDA) s->events++;
    return r;
}

static void rest(sim_t *s, int32_t x, int32_t y, int32_t z, int ms)
{
    for (int i = 0; i < ms / STEP_MS; i++) feed(s, x, y, z, 0, 0, 0);
}

static void test_fall_confirmed(void)
{
    printf("caída confirmada (libre + impacto + quietud + giro 90°)\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 2000);                 /* de pie, 2 s */
    for (int i = 0; i < 3; i++) feed(&s, 0, 0, 120, 40, 0, 10);   /* caída libre 60 ms */
    feed(&s, 0, 0, 3400, 60, 0, 20);               /* impacto 3.4 g */
    feed(&s, 0, 0, 3600, 40, 0, 10);
    for (int i = 0; i < 160; i++) feed(&s, GRAVITY, 0, 20, 0, 0, 0); /* tendida 3.2 s */
    CHECK(s.events == 1, "debe confirmar exactamente una caída");
    CHECK(axt_fall_peak_mg(&s.det) >= 3400, "el pico debe registrar el impacto");
    CHECK(axt_fall_rotation_deg(&s.det) > 80.0f, "el giro de postura debe superar 80°");
}

static void test_drop_on_table(void)
{
    printf("dejar la placa en la mesa (misma postura)\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 2000);
    for (int i = 0; i < 3; i++) feed(&s, 0, 0, 150, 30, 0, 0);
    feed(&s, 0, 0, 2900, 20, 0, 0);
    feed(&s, 0, 0, 3100, 10, 0, 0);
    for (int i = 0; i < 160; i++) feed(&s, 0, 0, GRAVITY, 0, 0, 0);
    CHECK(s.events == 0, "no debe confirmar caída sin cambio de postura");
    CHECK(s.last == AXT_FALL_DESCARTADA_POSTURA, "debe descartarse por postura");
}

static void test_impact_with_movement(void)
{
    printf("golpe seguido de movimiento\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 2000);
    for (int i = 0; i < 3; i++) feed(&s, 0, 0, 100, 50, 0, 0);
    feed(&s, 0, 0, 3300, 60, 0, 0);
    feed(&s, 0, 0, 3000, 30, 0, 0);
    for (int i = 0; i < 160; i++) {
        int32_t z = GRAVITY + ((i % 4) - 2) * 450;  /* ±900 mg de oscilación */
        feed(&s, 200, 0, z, 60, 0, 0);
    }
    CHECK(s.events == 0, "no debe confirmar caída si la persona sigue moviéndose");
    CHECK(s.last == AXT_FALL_DESCARTADA_MOVIMIENTO, "debe descartarse por movimiento");
}

static void test_walking(void)
{
    printf("caminata de 20 s\n");
    sim_t s;
    sim_init(&s);
    for (int i = 0; i < 1000; i++) {
        float phase = (float)i * 0.18f;
        int32_t z = GRAVITY + (int32_t)(250.0f * sinf(phase));
        int32_t x = (int32_t)(120.0f * sinf(phase * 0.5f));
        feed(&s, x, 0, z, 0, 0, 0);
    }
    CHECK(s.events == 0, "caminar no debe generar caídas");
}

static void test_jump_without_impact(void)
{
    printf("salto sin impacto\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 1000);
    for (int i = 0; i < 4; i++) feed(&s, 0, 0, 300, 0, 0, 0);
    rest(&s, 0, 0, GRAVITY, 1500);
    CHECK(s.events == 0, "un salto sin impacto no es caída");
    CHECK(!axt_fall_analyzing(&s.det), "el detector debe volver a reposo");
}

static void test_gyro_rejects_rotation(void)
{
    printf("giro continuo sin cambio de postura\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 2000);
    for (int i = 0; i < 3; i++) feed(&s, 0, 0, 120, 200, 0, 0);
    feed(&s, 0, 0, 3200, 250, 0, 0);
    feed(&s, 0, 0, 3000, 200, 0, 0);
    for (int i = 0; i < 160; i++) feed(&s, 0, 0, GRAVITY, 120, 0, 0);
    CHECK(s.events == 0, "girar el equipo no debe confirmar caída");
    CHECK(s.last == AXT_FALL_DESCARTADA_MOVIMIENTO, "el giro continuo descarta el evento");
}

static void test_reset(void)
{
    printf("reinicio del detector\n");
    sim_t s;
    sim_init(&s);
    rest(&s, 0, 0, GRAVITY, 1000);
    for (int i = 0; i < 3; i++) feed(&s, 0, 0, 100, 0, 0, 0);
    CHECK(axt_fall_analyzing(&s.det), "debe estar analizando tras la caída libre");
    axt_fall_reset(&s.det);
    CHECK(!axt_fall_analyzing(&s.det), "reiniciar debe limpiar el estado");
    rest(&s, 0, 0, GRAVITY, 1000);
    CHECK(s.events == 0, "no debe quedar ningún evento pendiente");
}

int main(void)
{
    test_fall_confirmed();
    test_drop_on_table();
    test_impact_with_movement();
    test_walking();
    test_jump_without_impact();
    test_gyro_rejects_rotation();
    test_reset();

    printf("\n%d comprobaciones, %d fallos\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
