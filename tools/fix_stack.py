# -*- coding: utf-8 -*-
import io
p = r"H:\wctos\wctos-multicolor-lcs\kernel\lxabi.h"
s = io.open(p, encoding="utf-8").read()
old1 = "        sp -= l + 1; lx_memcpy((void *)sp, env, l + 1); u64 envp0 = sp;\n        sp &= ~15ULL;"
new1 = "        sp -= l + 1; lx_memcpy((void *)sp, env, l + 1); u64 envp0 = sp;\n        { u64 need = (sp - 8 * (u64)(argc + 2)) & 15ULL; sp -= need; }"
assert old1 in s
s = s.replace(old1, new1)
old2 = "        *(u64 *)(sp + 8 * (argc + 1)) = 0;\n        sp &= ~15ULL;\n        (void)img_end;"
new2 = "        *(u64 *)(sp + 8 * (argc + 1)) = 0;\n        (void)img_end;"
assert old2 in s
s = s.replace(old2, new2)
io.open(p, "w", encoding="utf-8", newline="\n").write(s)
print("stack alignment fixed")