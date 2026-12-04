# SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause)
OUTPUT := .output
CLANG ?= clang
BPF_CFLAGS ?= -g -O2

ifeq ($(findstring -g,$(BPF_CFLAGS)),)
define BPF_FINALIZE
	$(Q)cp $(1) $(2)
endef
else
define BPF_FINALIZE
	$(Q)$(BPFTOOL) gen object $(2) $(1)
endef
endif

STRIP=aarch64-linux-gnu-strip

LIBBPF_OBJ := $(abspath ./libbpf.a)
BPFTOOL_OUTPUT ?= $(abspath ./)
BPFTOOL ?= $(BPFTOOL_OUTPUT)/bpftool
ARCH ?= $(shell uname -m | sed 's/x86_64/x86/' \
			 | sed 's/arm.*/arm/' \
			 | sed 's/aarch64/arm64/' \
			 | sed 's/ppc64le/powerpc/' \
			 | sed 's/mips.*/mips/' \
			 | sed 's/riscv64/riscv/' \
			 | sed 's/loongarch64/loongarch/')
VMLINUX := ../../vmlinux.h/include/$(ARCH)/vmlinux.h
# Use our own libbpf API headers and Linux UAPI headers distributed with
# libbpf to avoid dependency on system-wide headers, which could be missing or
# outdated
INCLUDES :=  -I../ -I$(OUTPUT) -I../../libbpf/include/uapi -I$(dir $(VMLINUX)) 
CFLAGS := -g -Wall
EXTRA_LDFLAGS += -static -static-libgcc -Wl,--warn-unresolved-symbols -l:libelf.a -l:libz.a
ALL_LDFLAGS := $(LDFLAGS) $(EXTRA_LDFLAGS)

# 显式指定默认目标，避免下面新增的 new-tools 目标改变 make 的默认行为。
.DEFAULT_GOAL := all

# 本变更新增的 libbpf 工具列表（不含已实现的 memleak）。
# 每移植完成一个工具，就把工具名追加到这里；构建规则对 APPS 中
# 的所有目标一视同仁，因此新工具自动获得 BPF 编译、skeleton 生成、
# 静态链接与 strip 的完整流程。TOOLS 可通过命令行覆盖，便于单独构建。
TOOLS ?= argdist bashreadline bindsnoop biolatency biolatpcts biopattern biosnoop biotop bitesize bpflist btrfsdist btrfsslower cachestat cachetop capable compactsnoop cpudist cpuunclaimed criticalstat dbslower dbstat dcsnoop dcstat deadlock dirtop drsnoop execsnoop exitsnoop ext4dist ext4slower f2fsslower filegone filelife fileslower filetop funccount funcinterval funclatency funcslower gethostlatency hardirqs inject killsnoop klockstat kvmexit llcstat mdflush mountsnoop mysqld_qslower netqtop nfsdist nfsslower offcputime offwaketime oomkill opensnoop pidpersec ppchcalls profile rdmaucma readahead runqlat runqlen runqslower shmsnoop slabratetop sofdsnoop softirqs solisten sslsniff stackcount statsnoop swapin syncsnoop syscount tcpaccept tcpcong tcpconnect tcpconnlat tcpdrop tcplife tcpretrans tcprtt tcpstates tcpsubnet tcpsynbl tcptop tcptracer threadsnoop tplist trace ttysnoop vfscount vfsstat virtiostat wakeuptime wqlat xfsdist xfsslower zfsdist zfsslower
APPS = memleak $(TOOLS)

# 除 pidpersec 已有专用实现外，其余工具共用同一份参数化 BPF/用户态模板。
GENERIC_TOOLS := $(filter-out pidpersec,$(TOOLS))

# 只构建本变更新增的工具，便于分批验证而不影响既有 memleak 产物。
.PHONY: new-tools
new-tools: $(TOOLS)

# 用户态测试用例：必须动态链接才会调用目标 libc 并被 uprobe 命中，
# 因此不复用主程序 ALL_LDFLAGS 中的 -static/libbpf/elf/zlib 选项。
TEST_DIR := tests
TESTS := leak_test normal_test precise_leak precise_normal
TEST_BINS := $(addprefix $(TEST_DIR)/,$(TESTS))


# Get Clang's default includes on this system. We'll explicitly add these dirs
# to the includes list when compiling with `-target bpf` because otherwise some
# architecture-specific dirs will be "missing" on some architectures/distros -
# headers such as asm/types.h, asm/byteorder.h, asm/socket.h, asm/sockios.h,
# sys/cdefs.h etc. might be missing.
#
# Use '-idirafter': Don't interfere with include mechanics except where the
# build would have failed anyways.
CLANG_BPF_SYS_INCLUDES ?= $(shell $(CLANG) -v -E - </dev/null 2>&1 \
	| sed -n '/<...> search starts here:/,/End of search list./{ s| \(/.*\)|-idirafter \1|p }')


CROSS_COMPILE=aarch64-linux-gnu-g
ifeq ($(V),1)
	Q =
	msg =
else
	Q = @
	msg = @printf '  %-8s %s%s\n'					\
		      "$(1)"						\
		      "$(patsubst $(abspath $(OUTPUT))/%,%,$(2))"	\
		      "$(if $(3), $(3))";
	MAKEFLAGS += --no-print-directory
endif

define allow-override
  $(if $(or $(findstring environment,$(origin $(1))),\
            $(findstring command line,$(origin $(1)))),,\
    $(eval $(1) = $(2)))
endef

$(call allow-override,CC,$(CROSS_COMPILE)cc)
$(call allow-override,LD,$(CROSS_COMPILE)ld)

.PHONY: all
all: $(APPS) $(TEST_BINS)

.PHONY: clean
clean:
	$(call msg,CLEAN)
	$(Q)rm -rf $(OUTPUT) $(APPS) $(TEST_BINS)

$(OUTPUT):
	$(call msg,MKDIR,$@)
	$(Q)mkdir -p $@


# Build BPF code
$(OUTPUT)/%.bpf.o: %.bpf.c $(LIBBPF_OBJ) $(wildcard $*.h) $(VMLINUX) | $(OUTPUT)
	$(call msg,BPF,$@)
	$(Q)$(CLANG) $(BPF_CFLAGS) -target bpf -D__TARGET_ARCH_$(ARCH)	      \
		     $(INCLUDES) $(CLANG_BPF_SYS_INCLUDES)		      \
		     -c $(filter %.c,$^) -o $(patsubst %.bpf.o,%.tmp.bpf.o,$@)
	$(call BPF_FINALIZE,$(patsubst %.bpf.o,%.tmp.bpf.o,$@),$@)

# Build one BPF object for all parameterized tools. Each tool receives a copy
# named after itself, so deployment keeps the required one-to-one pairing.
GENERIC_BPF_OBJ := $(OUTPUT)/bcc_generic_tool.bpf.o
$(GENERIC_BPF_OBJ): bcc_generic_tool.bpf.c bcc_tools_common.bpf.h $(VMLINUX) | $(OUTPUT)
	$(call msg,BPF,$@)
	$(Q)$(CLANG) $(BPF_CFLAGS) -target bpf -D__TARGET_ARCH_$(ARCH) \
		     $(INCLUDES) $(CLANG_BPF_SYS_INCLUDES) \
		     -c bcc_generic_tool.bpf.c -o $(patsubst %.bpf.o,%.tmp.bpf.o,$@)
	$(call BPF_FINALIZE,$(patsubst %.bpf.o,%.tmp.bpf.o,$@),$@)

$(foreach t,$(GENERIC_TOOLS),$(OUTPUT)/$(t).bpf.o): $(OUTPUT)/%.bpf.o: $(GENERIC_BPF_OBJ) | $(OUTPUT)
	$(call msg,COPY-BPF,$@)
	$(Q)cp $(GENERIC_BPF_OBJ) $@

# Generate BPF skeletons
$(OUTPUT)/%.skel.h: $(OUTPUT)/%.bpf.o | $(OUTPUT)
	$(call msg,GEN-SKEL,$@)
	$(Q)$(BPFTOOL) gen skeleton $< > $@

# Build user-space code
$(patsubst %,$(OUTPUT)/%.o,$(APPS)): %.o: %.skel.h

$(OUTPUT)/%.o: %.c $(wildcard $*.h) | $(OUTPUT)
	$(call msg,CC,$@)
	$(Q)$(CC) $(CFLAGS) $(INCLUDES) -c $(filter %.c,$^) -o $@

# Build user-space code for generic tools. All tools share the generic skeleton
# header; TOOL_<name> selects each tool's description and attachment point.
$(foreach t,$(GENERIC_TOOLS),$(OUTPUT)/$(t).o): $(OUTPUT)/%.o: bcc_generic_tool.c bcc_tool_runner.h bcc_tools_common.h bcc_tools_config.h $(OUTPUT)/bcc_generic_tool.skel.h | $(OUTPUT)
	$(call msg,CC,$@)
	$(Q)$(CC) $(CFLAGS) $(INCLUDES) -DTOOL_$* -c bcc_generic_tool.c -o $@

# Build application binary
$(APPS): %: $(OUTPUT)/%.o $(LIBBPF_OBJ)  | $(OUTPUT)
	$(call msg,BINARY,$@)
	echo "$(Q)$(CC) $(CFLAGS) $^ $(ALL_LDFLAGS) -lelf -lz -o $@"
	$(Q)$(CC) $(CFLAGS) $^ $(ALL_LDFLAGS)  -o $@
	$(Q)$(STRIP) $@

# Build userspace test programs. These are dynamically linked (no ALL_LDFLAGS),
# so they call the target libc and get hit by the allocator uprobes.
$(TEST_BINS): $(TEST_DIR)/%: $(TEST_DIR)/%.c
	$(call msg,CC,$@)
	$(Q)$(CC) -O0 -g $< -o $@

# delete failed targets
.DELETE_ON_ERROR:

# keep intermediate (.skel.h, .bpf.o, etc) targets
.SECONDARY:
