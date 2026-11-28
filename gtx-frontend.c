// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * GTX board bindings derived from aml_dvb_extern_wrappers.c
 * Copyright (C) 2025 Marek Czerski.
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/amlogic/aml_demod_common.h>
#include <media/dvb_frontend.h>
#include "cxd2878.h"
#include "m88rs6060.h"
#include "m88tc6800.h"

int m88rs6060_i2c_register(void);
static DEFINE_MUTEX(gtx_sat_lock);

static void gtx_reset_frontend(const struct gpio_config *reset)
{
	if (aml_gpio_is_valid(reset->pin)) {
		aml_gpio_direction_output(reset->pin, reset->value);
		msleep(100);
		aml_gpio_set_value(reset->pin, !reset->value);
		msleep(100);
	}
}

static struct dvb_frontend *gtx_attach_sat(const struct demod_config *cfg)
{
	/* The I2C core keeps platform_data for the lifetime of the board client. */
	static struct dvb_frontend *frontend;
	static struct m88rs6060_cfg config = {
		.fe = &frontend,
		.clk = 27000000,
		.i2c_wr_max = 33,
		.tuner_adr = 0x2c,
		.repeater_value = 0x11,
	};
	struct i2c_board_info info = {
		I2C_BOARD_INFO("gtx-m88rs6060", cfg->i2c_addr),
		.platform_data = &config,
	};
	struct i2c_client *client;
	struct dvb_frontend *result;

	mutex_lock(&gtx_sat_lock);
	if (READ_ONCE(frontend))
		goto out;
	config.demod_adr = cfg->i2c_addr;
	config.ts_mode = cfg->ts_out_mode ? MtFeTsOutMode_Parallel : MtFeTsOutMode_Serial;
	gtx_reset_frontend(&cfg->reset);
	client = i2c_new_client_device(cfg->i2c_adap, &info);
	if (IS_ERR(client))
		goto out;
	if (!client->dev.driver || !frontend) {
		i2c_unregister_device(client);
		frontend = NULL;
	}
out:
	result = READ_ONCE(frontend);
	mutex_unlock(&gtx_sat_lock);
	return result;
}

static struct dvb_frontend *gtx_attach_sony(const struct demod_config *cfg)
{
	const struct tuner_config *tuner = &cfg->tuner0;
	struct dvb_frontend *fe;
	struct m88tc6800_config rf;
	bool gpio2_antenna = of_machine_is_compatible("gtmedia,gt-combo");
	struct cxd2878_config config = {
		.addr_slvt = cfg->i2c_addr,
		.xtal = cfg->xtal,
		.tuner_addr = tuner->id == AM_TUNER_M88TC6K ? 0 : 0x60,
		.terrestrial_if = tuner->id == AM_TUNER_M88TC6K ? SONY_DEMOD_MAKE_IFFREQ_CONFIG(4.5) : 0,
		.tuner_xtal = SONY_ASCOT3_XTAL_24000KHz,
		.ts_mode = cfg->ts_out_mode,
		.ts_ser_data = cfg->ts_data_pin,
		.ts_clk = cfg->ts_clk,
		.ts_clk_mask = 1,
		.lock_flag = !gpio2_antenna,
		.antenna_power_gpio2 = gpio2_antenna,
	};

	gtx_reset_frontend(&cfg->reset);
	fe = cxd2878_attach(&config, cfg->i2c_adap);
	if (!fe || tuner->id != AM_TUNER_M88TC6K)
		return fe;

	rf = (struct m88tc6800_config) {
		.addr = tuner->i2c_addr,
		.xtal = tuner->xtal ? 27000 : 24000,
		.xtal_cap = tuner->xtal_cap,
		.dac_gain = 2,
		.dac = 4570,
	};
	if (!tuner->i2c_adap || !m88tc6800_attach(fe, tuner->i2c_adap, &rf)) {
		dev_err(&cfg->i2c_adap->dev, "M88TC6800 attach failed at 0x%02x\n", rf.addr);
		fe->ops.release(fe);
		return NULL;
	}
	return fe;
}

static int __init gtx_frontends_init(void)
{
	int ret = m88rs6060_i2c_register();

	if (ret)
		return ret;
	demod_attach_register_cb(AM_DTV_DEMOD_M88DM6K, gtx_attach_sat);
	demod_attach_register_cb(AM_DTV_DEMOD_CXD2878, gtx_attach_sony);
	return 0;
}

/* The vendor core retains these callbacks for the life of the receiver. */
module_init(gtx_frontends_init);
MODULE_DESCRIPTION("GTMedia GTX Combo DVB frontends");
MODULE_LICENSE("GPL");
