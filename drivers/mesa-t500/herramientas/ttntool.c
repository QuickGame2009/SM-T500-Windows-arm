/* ttntool archivo.tgsi : pasa un shader TGSI por tgsi_to_nir y ir3, con la GPU fingida (herramienta local) */
#include <stdio.h>
#include <fcntl.h>
#include "util/u_inlines.h"
#include "tgsi/tgsi_text.h"
#include "tgsi/tgsi_dump.h"
#include "compiler/glsl_types.h"
#include "util/xmlconfig.h"
#include "util/driconf.h"
#include "freedreno_screen.h"
#include "freedreno_context.h"
#include "ir3/ir3_gallium.h"
#include "nir/tgsi_to_nir.h"
static const driOptionDescription od[] = {
#include "driinfo_freedreno.h"
};
static driOptionCache oi, oo;
int main(int n, char **a)
{
   static char t[65536]; static struct tgsi_token tok[8192];
   FILE *f = fopen(a[1], "r"); t[fread(t, 1, sizeof(t) - 1, f)] = 0;
   if (!tgsi_text_translate(t, tok, 8192)) { puts("TGSI mal"); return 1; }
   driParseOptionInfo(&oi, od, ARRAY_SIZE(od));
   const struct pipe_screen_config c = { .options = &oo, .options_info = &oi };
   glsl_type_singleton_init_or_ref();
   struct pipe_screen *s = fd_screen_create(open("/dev/dri/renderD128", O_RDWR), &c, NULL);
   if (!s) { puts("sin pantalla"); return 1; }
   struct pipe_context *p = s->context_create(s, NULL, 0);
   struct pipe_shader_state st = { .type = PIPE_SHADER_IR_TGSI, .tokens = tok };
   void *h = p->create_fs_state(p, &st);
   struct ir3_shader *sh = ir3_get_shader(h);
   struct ir3_shader_key k = { 0 };
   static struct util_debug_callback db; struct ir3_shader_variant *v = ir3_shader_variant(sh, k, false, &db);
   const struct ir3_const_state *cs = ir3_const_state(v);
   printf("constlen %d num_ubos %d app %d consts_ubo %d num_samp %d\n", v->constlen, cs->num_ubos, cs->num_app_ubos, cs->consts_ubo.idx, v->num_samp);
   for (unsigned i = 0; i < cs->ubo_state.num_enabled; i++) printf("rango ubo %u: %u..%u -> c%u\n", cs->ubo_state.range[i].ubo.block, cs->ubo_state.range[i].start, cs->ubo_state.range[i].end, cs->ubo_state.range[i].offset / 16);
   return 0;
}
