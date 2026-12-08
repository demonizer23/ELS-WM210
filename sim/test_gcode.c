#include <stdio.h>
#include <math.h>
#include <string.h>
#include "config.h"
#include "motion.h"
#include "spindle.h"
#include "gcode.h"
#include "hw.h"
extern double sim_enc; extern int32_t sim_steps[];
static const char *prog[] = {
 "G21 G90 G95 (тест)", "M3 S500", "G0 X20 Z1", "G1 Z-10 F0.1", "G2 X30 Z-15 R5",
 "G1 X30 Z-20", "G3 X20 Z-25 I-5 K0", "G0 X40", "G0 Z0", "G33 Z-12 K1.5", "G0 X50", "M5", "M30", 0 };
static int li;
static int rd(char *b, int n){ if(!prog[li]) return -1; strncpy(b,prog[li++],n); return (int)strlen(b); }
static double maxr_err;
int main(void){
  hw_init(); cfg_defaults(); CFG.x_enabled=1; mot_init(); sp_init();
  mot_set_work(AX_Z,0); mot_set_work(AX_X,40);   /* резец на Ø40 */
  gc_start(rd,"test");
  double rpm=0; int ms;
  for(ms=0; ms<200000; ms++){
    gc_feed();
    rpm += ((sp_running()?500:0)-rpm)*0.002;
    for(int t=0;t<50;t++){ sim_enc += rpm/60*4000/50000.; motion_step_isr(); }
    sp_tick_1k(); gc_tick_1k();
    double z=sim_steps[0]/mot_spm(0), x=sim_steps[1]/mot_spm(1);
    double wz=mot_mach_to_work(0,z), wx=mot_mach_to_work(1,x);
    if (gc_line()==5 && wz<-10.05 && wz>-14.95){ /* дуга G2 R5: центр Z-10 X(рад)=15 -> wx в диаметре */
      double r=hypot(wz+10, wx/2-15); if (fabs(r-5)>maxr_err) maxr_err=fabs(r-5); }
    if (gc_state()==GC_DONE || gc_state()==GC_ERR) break;
  }
  printf("state=%d msg='%s' ms=%d\n", gc_state(), gc_msg(), ms);
  printf("final work Z=%.4f X(диам)=%.4f  max arc radius err=%.4f mm\n",
     mot_work(AX_Z), mot_work(AX_X), maxr_err);
}
