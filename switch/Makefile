EXLAUNCH_DIR ?= ../exlaunch
WORK := $(CURDIR)/build.work/module
OUT := $(CURDIR)/out/exefs
PROGRAM_ID := 0100F2C0115B6000
LONK_PROFILE ?= observe
ifeq ($(LONK_PROFILE),canary)
PROFILE_DEFINE := LONK_PROFILE_CANARY
ACTIVE_FLAG := 0
else ifneq ($(filter observe observe-recomp,$(LONK_PROFILE)),)
PROFILE_DEFINE := LONK_PROFILE_OBSERVE_2DAB68
ACTIVE_FLAG := 0
else ifneq ($(filter observe-2dabb8 observe-2dabb8-recomp,$(LONK_PROFILE)),)
PROFILE_DEFINE := LONK_PROFILE_OBSERVE_2DABB8
ACTIVE_FLAG := 0
else ifeq ($(LONK_PROFILE),follow-recomp)
PROFILE_DEFINE := LONK_PROFILE_FOLLOW_RECOMP
ACTIVE_FLAG := 1
else ifeq ($(LONK_PROFILE),full-recomp)
PROFILE_DEFINE := LONK_PROFILE_FULL_RECOMP
ACTIVE_FLAG := 1
else
$(error Unsupported LONK_PROFILE)
endif
ifneq ($(words $(LONK_PROFILE)),1)
$(error Select a single LONK_PROFILE)
endif
PROFILE_FLAGS := -D$(PROFILE_DEFINE)=1 -DLONK_GUEST_ALLOW_ACTIVE=$(ACTIVE_FLAG)
ifneq ($(filter %-recomp,$(LONK_PROFILE)),)
PROFILE_FLAGS += -DLONK_MEM_BOUNDS_ONLY=1
endif
ifeq ($(LONK_PROFILE),full-recomp)
PROFILE_FLAGS += -DLONK_SD_COMMANDS=1
endif

.PHONY: all stage clean test
all: stage
	@test -n "$(DEVKITPRO)" || { echo "Set DEVKITPRO or run ./build_docker.sh"; exit 1; }
	$(MAKE) -C "$(WORK)" all LOAD_KIND=Module PROGRAM_ID=$(PROGRAM_ID) C_FLAGS="$(PROFILE_FLAGS)"
	test -s "$(WORK)/deploy/subsdk9" && test -s "$(WORK)/deploy/main.npdm"
	python3 npdm/verify.py finish $(LONK_PROFILE) "$(WORK)/deploy/main.npdm"
	python3 tests/verify_module.py "$(WORK)/module.elf" "$(WORK)/deploy/subsdk9" --profile $(LONK_PROFILE) --write-manifest
	mkdir -p "$(OUT)"
	cp "$(WORK)/deploy/subsdk9" "$(WORK)/deploy/main.npdm" "$(WORK)/deploy/lonk_exefs_manifest.json" "$(OUT)/"
	python3 tests/verify_module.py --profile $(LONK_PROFILE) --check-manifest "$(OUT)"

stage:
	@test -f "$(EXLAUNCH_DIR)/misc/mk/module.mk" || { echo "Set EXLAUNCH_DIR to the pinned exlaunch checkout"; exit 1; }
	rm -rf "$(WORK)"
	mkdir -p "$(WORK)"
	cp -R "$(EXLAUNCH_DIR)/source" "$(EXLAUNCH_DIR)/misc" "$(EXLAUNCH_DIR)/Makefile" "$(EXLAUNCH_DIR)/config.mk" "$(WORK)/"
	# Keep the module initializer and exception vector only. Horizon's loader
	# owns BSS and relocation. Normalize CRLF before patching across platforms.
	for file in source/lib/init/init.cpp source/lib/init/crt0.s misc/link.ld misc/specs/module.specs misc/mk/common.mk; do \
	    tr -d '\r' < "$(EXLAUNCH_DIR)/$$file" > "$(WORK)/$$file"; \
	done
	sed -e '/Optionally exported by program/d' -e '/exl_init(/d' \
	    -e '/Called when loaded as the entrypoint/,$$d' \
	    "$(WORK)/source/lib/init/init.cpp" > "$(WORK)/init.cpp"
	echo '}' >> "$(WORK)/init.cpp"
	mv "$(WORK)/init.cpp" "$(WORK)/source/lib/init/init.cpp"
	patch -d "$(WORK)" -p1 -F0 < patches/sdk20.patch
ifeq ($(LONK_PROFILE),full-recomp)
	sed 's/ -z defs / /' "$(WORK)/misc/specs/module.specs" > "$(WORK)/module.specs"
	mv "$(WORK)/module.specs" "$(WORK)/misc/specs/module.specs"
endif
	awk '/^entrypoint:/ { print "entrypoint: b exl_exception_entry" } \
	     /^entrypoint:/,/^    [.]word 0xdeadbeef/ { next } !/^[.]hidden exl_nx_module_runtime/' \
	    "$(WORK)/source/lib/init/crt0.s" > "$(WORK)/crt0.s"
	mv "$(WORK)/crt0.s" "$(WORK)/source/lib/init/"
	python3 npdm/verify.py prepare $(LONK_PROFILE) "$(WORK)/config.json"
	rm "$(WORK)/source/program/main.cpp"
	cp src/hook_v143.cpp src/image_v143.hpp "$(WORK)/source/program/"
	mkdir -p "$(WORK)/src"
ifeq ($(LONK_PROFILE),canary)
	cp ../src/lonk_guest_core.h ../src/lonk_platform.h "$(WORK)/src/"
else
	cp -R ../src/. "$(WORK)/src/"
	cp src/mem_safe.* src/pad_v143.* src/probe.s "$(WORK)/source/program/"
	printf '%s\n' '#define LONK_TARGET_GUEST 1' '#define TOTK_GAME_V143 1' '#include "../../src/lonk_guest_core.c"' > "$(WORK)/source/program/guest.c"
	printf '\n%s\n' 'guest.o: CFLAGS += -std=gnu11 -Wno-error=unused-function -Wno-error=unused-variable -Wno-error=format-truncation' >> "$(WORK)/misc/mk/common.mk"
endif

test:
	./tests/run.sh

clean:
	rm -rf build.work out/exefs
