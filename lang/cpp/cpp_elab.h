#ifndef WASMICC_CPP_ELAB_H
#define WASMICC_CPP_ELAB_H

#include "c_ast.h"
#include "cpp_tree.h"
#include "source/arena.h"
#include "source/diag.h"

int wasmicc_cx_elaborate(
    wasmicc_arena *arena,
    const wasmicc_source_mgr *src,
    wasmicc_diag_list *diags,
    const wasmicc_cx_tu *cx_tu,
    wasmicc_c_tu *out_c_tu
);

#endif /* WASMICC_CPP_ELAB_H */
