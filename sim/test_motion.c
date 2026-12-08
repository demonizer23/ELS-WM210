/* Тест: резьба 1.5 мм на 300 об/мин, 3 прохода, проверка шага и совпадения фазы */
#include <stdio.h>
#include <math.h>
#include "config.h"
#include "motion.h"
#include "spindle.h"
#include "ops.h"
#include "hw.h"
extern double sim_enc; extern int32_t sim_steps[]; extern uint32_t sim_tick, sim_dir_violations, sim_ms_ctr;
void hw_init(void);

static double rpm_now = 300;
static void run_ms(int ms, FILE *log)
{
    for (int m = 0; m < ms; m++) {
        for (int t = 0; t < 50; t++) {
            sim_enc += rpm_now / 60.0 * 4000.0 / 50000.0;
            sim_tick++;
            motion_step_isr();
        }
        sim_ms_ctr++;
        sp_tick_1k();
        ops_tick_1k();
        if (log && (m % 2) == 0) fprintf(log, "%f %f\n", sim_enc, sim_steps[AX_Z] / mot_spm(AX_Z));
    }
}

int main(void)
{
    hw_init(); cfg_defaults(); mot_init(); sp_init();
    printf("spm Z = %.3f\n", mot_spm(AX_Z));
    run_ms(500, 0);   /* разгон шпинделя (уже 300) */
    ops_job_t j = { .type = OPT_THREAD, .axis = AX_Z, .start = 0, .end = -20, .pitch = 1.5f,
                    .starts = 1, .start_idx = 0, .auto_return = true };
    ops_begin(&j);
    double ph[3][2];
    for (int p = 0; p < 3; p++) {
        ops_confirm();
        int guard = 0;
        /* фиксируем позицию в середине прохода и фазу шпинделя */
        while (ops_state() != OS_PASS && guard++ < 10000) run_ms(1, 0);
        while (mot_pos(AX_Z) > -10.0f && guard++ < 100000) run_ms(1, 0);
        double z = sim_steps[AX_Z] / mot_spm(AX_Z);
        double ang = fmod(sim_enc, 4000.0) / 4000.0;           /* доля оборота */
        /* ожидаемо: z + pitch*ang ≈ const (mod pitch) */
        double phase = fmod(z / 1.5 + ang + 100.0, 1.0);
        ph[p][0] = z; ph[p][1] = phase;
        while (ops_state() != OS_WAIT && guard++ < 200000) run_ms(1, 0);
        printf("pass %d: z@mid=%.4f phase=%.5f end pos=%.4f state=%d passes=%d\n", p+1, z, phase,
               sim_steps[AX_Z] / mot_spm(AX_Z), ops_state(), ops_passes());
        if (p == 1) rpm_now = 280;  /* обороты «просели» — фаза должна сохраниться */
    }
    /* шаг внутри прохода: замер по логам */
    printf("phase spread: %.5f rev (%.4f mm)\n", fabs(ph[0][1]-ph[2][1]), fabs(ph[0][1]-ph[2][1])*1.5);
    printf("dir setup violations: %u, mot pos=%.4f drv pos=%.4f\n", sim_dir_violations,
           mot_pos(AX_Z), sim_steps[AX_Z] / mot_spm(AX_Z));

    /* проверка шага: точка на 30%..70% хода */
    rpm_now = 300; ops_confirm();
    int g = 0;
    while (mot_pos(AX_Z) > -5 && g++ < 100000) run_ms(1, 0);
    double e1 = sim_enc, z1 = sim_steps[AX_Z] / mot_spm(AX_Z);
    while (mot_pos(AX_Z) > -15 && g++ < 100000) run_ms(1, 0);
    double e2 = sim_enc, z2 = sim_steps[AX_Z] / mot_spm(AX_Z);
    printf("measured pitch = %.6f mm/rev\n", -(z2 - z1) / ((e2 - e1) / 4000.0));
    return 0;
}
