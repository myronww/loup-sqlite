#!/usr/bin/env python3
"""Writes the amalgamation the AST oracle builds on (decision 0006): oracle/build/sqlite3-ast.c, a copy of
oracle/vendor/sqlite3.c with these changes, each checked to apply exactly where expected.

1. In yy_reduce, the grammar's actions call the hooks of ast-hooks.h (included just before yy_reduce) in place of
   the code generators the port has not reached yet, and of sqlite3MultiValues and sqlite3MultiValuesEnd, whose
   co-routine comes with E14. The hooks record each call and its arguments.
2. exprNodeIsConstantFunction finds no function: the function registry comes with E19, and until then the
   port finds none either.
3. sqlite3TreeViewExpr reads iTable, iColumn, iAgg, pAggInfo, w and y only in a node of full size: a node
   copied with EXPRDUP_REDUCE has no room for them, and C would print whatever follows it in memory. Such a
   node prints 0 for them, as the port's does.
4. printf's %p prints, in place of an address, the order in which the object was first printed since the last
   recorded call (katPtrId in ast-hooks.h), so the record does not depend on where objects are.

Usage: patch-ast.py <vendor/sqlite3.c> <out.c> <hooks.h path>
"""
import re
import sys

STUBS = [
    "FinishCoding", "BeginTransaction", "EndTransaction", "Savepoint", "StartTable", "EndTable", "AddColumn",
    "AddDefaultValue", "AddNotNull", "AddPrimaryKey", "CreateIndex", "AddCheckConstraint", "CreateForeignKey",
    "DeferForeignKey", "AddCollateType", "AddGenerated", "DropTable", "CreateView", "Select", "DeleteFrom",
    "Update", "Insert", "AddReturning", "DropIndex", "Vacuum", "Pragma", "FinishTrigger", "BeginTrigger",
    "DropTrigger", "Attach", "Detach", "Reindex", "Analyze", "AlterRenameTable", "AlterFinishAddColumn",
    "AlterDropColumn", "AlterBeginAddColumn", "AlterRenameColumn", "VtabFinishParse", "VtabBeginParse",
    "VtabArgInit", "VtabArgExtend", "MultiValues", "MultiValuesEnd",
]


def replace_once(s, old, new, what):
    n = s.count(old)
    if n != 1:
        sys.exit("patch-ast: %s: expected 1 match, found %d" % (what, n))
    return s.replace(old, new)


def main():
    src, out, hooks = sys.argv[1], sys.argv[2], sys.argv[3]
    s = open(src, encoding="latin-1").read()

    # 1. The hooks in yy_reduce
    start = s.index("static YYACTIONTYPE yy_reduce(")
    end = s.index("** The following code executes when the parse fails", start)
    body = s[start:end]
    total = 0
    for name in STUBS:
        pat = re.compile(r"\bsqlite3%s\(" % name)
        body, n = pat.subn("kat%s(" % name, body)
        if n == 0:
            sys.exit("patch-ast: sqlite3%s is not called in yy_reduce" % name)
        total += n
    s = s[:start] + '#include "%s"\n' % hooks + body + s[end:]

    # 2. No function is found while testing for a constant
    old = ("  db = pWalker->pParse->db;\n"
           "  pDef = sqlite3FindFunction(db, pExpr->u.zToken, n, ENC(db), 0);\n")
    s = replace_once(s, old, "  db = pWalker->pParse->db;\n"
                     "  pDef = 0; (void)db; /* oracle: no functions until E19 */\n", "exprNodeIsConstantFunction")

    # 3. sqlite3TreeViewExpr reads the fields past a reduced node's size only in a full-size node
    start = s.index("SQLITE_PRIVATE void sqlite3TreeViewExpr(TreeView *pView, const Expr *pExpr, u8 moreToFollow){")
    end = s.index("\n}\n", start) + 3
    body = s[start:end]
    for field in ["iTable", "iColumn", "iAgg", "pAggInfo", "w.iJoin", "y.pTab", "y.sub.regReturn", "y.sub.iAddr"]:
        body = body.replace("pExpr->%s" % field, "KAT_X(pExpr,%s)" % field)
    for field in ["iTable", "iColumn"]:
        body = body.replace("pExpr->pLeft->%s" % field, "KAT_X(pExpr->pLeft,%s)" % field)
    guard = ("/* oracle: the fields past EXPR_REDUCEDSIZE read 0 in a reduced node (patch-ast.py) */\n"
             "#define KAT_X(p,f) ((((p)->flags & (EP_Reduced|EP_TokenOnly))==0) ? (p)->f : 0)\n")
    s = s[:start] + guard + body + s[end:]

    # 4. %p: the order of first printing, not the address
    decl = "static u64 katPtrId(u64);\n"
    anchor = "SQLITE_API void sqlite3_str_vappendf(\n"
    s = replace_once(s, anchor, decl + anchor, "sqlite3_str_vappendf")
    s = replace_once(s, "        if( longvalue==0 ) flag_alternateform = 0;\n",
                     "        if( xtype==etPOINTER ) longvalue = katPtrId(longvalue);\n"
                     "        if( longvalue==0 ) flag_alternateform = 0;\n", "etPOINTER")

    open(out, "w", encoding="latin-1").write(s)
    print("patch-ast: %d calls hooked; wrote %s" % (total, out))


if __name__ == "__main__":
    main()
