/* CPU at full clock while keys come in (src/cpuboost.c), on a fake cpufreq
 * folder: nothing touches the computer's own CPU settings. */
#include <stdio.h>
#include <string.h>
#include "../../src/cpuboost.h"
#include "../support/check.h"
#include "../support/tmpdir.h"

/* The Kindle's limits: 160 MHz to 800 MHz, ondemand. */
static int fake_cpufreq(struct tmpdir *t)
{
	if (tmpdir_make(t, "cpuboost"))
		return -1;
	tmpdir_write(t, "scaling_min_freq", "160000\n");
	tmpdir_write(t, "scaling_max_freq", "800000\n");
	tmpdir_write(t, "scaling_governor", "ondemand\n");
	return 0;
}

static const char *min_now(const struct tmpdir *t)
{
	static char buf[32];

	if (tmpdir_read(t, "scaling_min_freq", buf, sizeof buf) < 0)
		return "";
	buf[strcspn(buf, "\n")] = 0;
	return buf;
}

static void legge_i_limiti(void)
{
	struct tmpdir t;
	struct cpuboost b;

	if (fake_cpufreq(&t))
		return;
	CHECK(cpuboost_init(&b, t.path) == 0);
	CHECK_EQ_STR(b.min, "160000");
	CHECK_EQ_STR(b.max, "800000");
	CHECK_EQ_STR(b.governor, "ondemand");
	CHECK(!b.on);
	tmpdir_remove(&t);
}

static void un_tasto_porta_la_cpu_al_massimo(void)
{
	struct tmpdir t;
	struct cpuboost b;

	if (fake_cpufreq(&t))
		return;
	cpuboost_init(&b, t.path);
	CHECK(cpuboost_key(&b, 1000) == 1);
	CHECK_EQ_STR(min_now(&t), "800000");
	CHECK(cpuboost_key(&b, 1200) == 0);                     /* already on: no second write */
	tmpdir_remove(&t);
}

static void dopo_la_pausa_torna_il_minimo(void)
{
	struct tmpdir t;
	struct cpuboost b;

	if (fake_cpufreq(&t))
		return;
	cpuboost_init(&b, t.path);
	cpuboost_key(&b, 1000);
	cpuboost_key(&b, 1800);                                 /* a second key moves the pause on */
	CHECK(cpuboost_idle(&b, 2700, 1000) == 0);
	CHECK_EQ_STR(min_now(&t), "800000");
	CHECK(cpuboost_idle(&b, 2800, 1000) == 1);
	CHECK_EQ_STR(min_now(&t), "160000");
	CHECK(cpuboost_idle(&b, 9000, 1000) == 0);              /* off already */
	CHECK(cpuboost_key(&b, 9100) == 1);                     /* and on again at the next key */
	tmpdir_remove(&t);
}

static void spegnere_subito(void)
{
	struct tmpdir t;
	struct cpuboost b;

	if (fake_cpufreq(&t))
		return;
	cpuboost_init(&b, t.path);
	cpuboost_key(&b, 1000);
	cpuboost_off(&b);                                       /* before suspend */
	CHECK_EQ_STR(min_now(&t), "160000");
	CHECK(!b.on);
	tmpdir_remove(&t);
}

static const char *file_now(const struct tmpdir *t, const char *name)
{
	static char buf[32];

	if (tmpdir_read(t, name, buf, sizeof buf) < 0)
		return "";
	buf[strcspn(buf, "\n")] = 0;
	return buf;
}

static void dopo_il_risveglio_si_riallinea(void)
{
	struct tmpdir t;
	struct cpuboost b;

	if (fake_cpufreq(&t))
		return;
	cpuboost_init(&b, t.path);
	cpuboost_key(&b, 1000);                                 /* a key just before the screensaver */
	tmpdir_write(&t, "scaling_governor", "performance\n");  /* changed behind our back */
	cpuboost_resync(&b);
	CHECK(!b.on);
	CHECK_EQ_STR(file_now(&t, "scaling_min_freq"), "160000");
	CHECK_EQ_STR(file_now(&t, "scaling_max_freq"), "800000");  /* back to its own maximum */
	CHECK_EQ_STR(file_now(&t, "scaling_governor"), "ondemand");
	CHECK(cpuboost_key(&b, 2000) == 1);                     /* and the boost works again */
	CHECK_EQ_STR(min_now(&t), "800000");
	tmpdir_remove(&t);
}

static void senza_cpufreq_non_fa_nulla(void)
{
	struct tmpdir t;
	struct cpuboost b;

	CHECK(cpuboost_init(&b, "") == -1);                     /* the PC builds */
	CHECK(cpuboost_init(&b, "/no/such/cpufreq") == -1);
	CHECK(cpuboost_key(&b, 1000) == 0);
	CHECK(cpuboost_idle(&b, 9000, 1000) == 0);
	cpuboost_resync(&b);                                    /* nothing to write to */
	if (tmpdir_make(&t, "cpuboost"))
		return;
	tmpdir_write(&t, "scaling_min_freq", "800000\n");       /* one clock only: nothing to gain */
	tmpdir_write(&t, "scaling_max_freq", "800000\n");
	CHECK(cpuboost_init(&b, t.path) == -1);
	CHECK(cpuboost_key(&b, 1000) == 0);
	tmpdir_remove(&t);
}

int main(void)
{
	puts("cpuboost_test");
	RUN("Si leggono i limiti e il governatore della CPU", legge_i_limiti);
	RUN("Un tasto porta la CPU al massimo, una volta sola", un_tasto_porta_la_cpu_al_massimo);
	RUN("Dopo una pausa senza tasti il minimo torna quello di prima", dopo_la_pausa_torna_il_minimo);
	RUN("Prima della sospensione il minimo torna subito", spegnere_subito);
	RUN("Dopo il risveglio frequenze e governatore tornano quelli di partenza", dopo_il_risveglio_si_riallinea);
	RUN("Senza cpufreq, o con una sola frequenza, non si tocca nulla", senza_cpufreq_non_fa_nulla);
	return test_summary("cpuboost_test");
}
