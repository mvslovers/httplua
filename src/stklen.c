/*
 * C stack of one HTTPLUA request.
 *
 * The C library takes the stack of a program as one contiguous block, when
 * the program starts, and every request starts HTTPLUA anew. Its default is
 * 256 KB; requests that run at the same time need one block each.
 *
 * lua370 1.2.0 and later read the size at run time and end a recursion with
 * the Lua error "C stack overflow" while 32 KB are still free. A smaller
 * value here therefore costs nesting depth, not safety.
 */
unsigned __stklen = 128 * 1024;
