obj-m += gtx_frontends.o
gtx_frontends-y := gtx-frontend.o m88rs6060.o cxd2878.o m88tc6800.o m88tc6800_priv.o
# A separate USB DVB driver can export the generic cxd2878_attach symbol.
ccflags-y += -Dcxd2878_attach=gtx_cxd2878_attach
