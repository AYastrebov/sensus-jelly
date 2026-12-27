# The build is the kit's: kit/app.mk has the targets (make, make test, make run, make dist).
# make KIT=../sensus-kit   with a kit that is being changed, instead of the pinned one
KIT ?= kit
# The folder of the logs on a unit. It never changes again, whatever the app is called later.
LOG_NAME := Jelly
# there is no maths library: a square root is the processor's own
OWN_CFLAGS := -fno-math-errno
include $(KIT)/app.mk

# The kit's simulator does not answer glGetVertexAttribPointerv, so `make run` cannot show this app: use this one.
.PHONY: run-local
run-local: pkg
	mkdir -p build/root
	KIT=$(abspath $(KIT)) tools/ihu-tile-sim.py $(EXE:build/%=$(PKG)/%) --id $(PACKAGE) --root build/root
