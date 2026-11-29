# Lab modules. Plain build: y2_gdma.ko and y2_gstream.ko. GDMOD=/GSMOD=<name> builds the same source under another
# module name so a changed version can load beside the first (CONFIG_MODULE_UNLOAD=n on the player).
ifeq ($(GSMOD),y2_dcmpoke)
obj-m := y2_dcmpoke.o
else ifeq ($(GSMOD),y2_dcmpoke2)
obj-m := y2_dcmpoke2.o
y2_dcmpoke2-y := y2_dcmpoke.o
else ifeq ($(GSMOD),y2_gstream)
obj-m := y2_gstream.o
else ifneq ($(GSMOD),)
obj-m := $(GSMOD).o
$(GSMOD)-y := y2_gstream.o
else ifneq ($(GDMOD),)
obj-m := $(GDMOD).o
$(GDMOD)-y := y2_gdma.o
else
obj-m := y2_gdma.o y2_gstream.o
endif
