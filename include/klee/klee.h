/*===-- klee.h --------------------------------------------------*- C++ -*-===//
//
//                     The KLEE Symbolic Virtual Machine
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===*/

#ifndef KLEE_H
#define KLEE_H

#include "stdint.h"
#include "stddef.h"

#ifdef __cplusplus
extern "C" {
#endif

  /* Add an accesible memory object at a user specified location. It
   * is the users responsibility to make sure that these memory
   * objects do not overlap. These memory objects will also
   * (obviously) not correctly interact with external function
   * calls.
   */
  void klee_define_fixed_object(void *addr, size_t nbytes);

  /* klee_make_symbolic - Make the contents of the object pointer to by \arg
   * addr symbolic.
   *
   * \arg addr - The start of the object.
   * \arg nbytes - The number of bytes to make symbolic; currently this *must*
   * be the entire contents of the object.
   * \arg name - A name used for identifying the object in messages, output
   * files, etc. If NULL, object is called "unnamed".
   */
  void klee_make_symbolic(void *addr, size_t nbytes, const char *name);

  /* klee_range - Construct a symbolic value in the signed interval
   * [begin,end).
   *
   * \arg name - A name used for identifying the object in messages, output
   * files, etc. If NULL, object is called "unnamed".
   */
  int klee_range(int begin, int end, const char *name);

  /*  klee_int - Construct an unconstrained symbolic integer.
   *
   * \arg name - An optional name, used for identifying the object in messages,
   * output files, etc.
   */
  int klee_int(const char *name);

  /* klee_silent_exit - Terminate the current KLEE process without generating a
   * test file.
   */
  __attribute__((noreturn))
  void klee_silent_exit(int status);

  /* klee_abort - Abort the current KLEE process. */
  __attribute__((noreturn))
  void klee_abort(void);  

  /* klee_report_error - Report a user defined error and terminate the current
   * KLEE process.
   *
   * \arg file - The filename to report in the error message.
   * \arg line - The line number to report in the error message.
   * \arg message - A string to include in the error message.
   * \arg suffix - The suffix to use for error files.
   */
  __attribute__((noreturn))
  void klee_report_error(const char *file, 
			 int line, 
			 const char *message, 
			 const char *suffix);

  /* called by checking code to get size of memory. */
  size_t klee_get_obj_size(void *ptr);

  /* print the tree associated w/ a given expression. */
  void klee_print_expr(const char *msg, ...);

  /* NB: this *does not* fork n times and return [0,n) in children.
   * It makes n be symbolic and returns: caller must compare N times.
   */
  uintptr_t klee_choose(uintptr_t n);

  /* special klee assert macro. this assert should be used when path consistency
   * across platforms is desired (e.g., in tests).
   * NB: __assert_fail is a klee "special" function
   */
# define klee_assert(expr)                                              \
  ((expr)                                                               \
   ? (void) (0)                                                         \
   : __assert_fail (#expr, __FILE__, __LINE__, __PRETTY_FUNCTION__))    \

  /* Return true if the given value is symbolic (represented by an
   * expression) in the current state. This is primarily for debugging
   * and writing tests but can also be used to enable prints in replay
   * mode.
   */
  unsigned klee_is_symbolic(uintptr_t n);


  /* Return true if replaying a concrete test case using the libkleeRuntime library
   * Return false if executing symbolically in KLEE.
   */
  unsigned klee_is_replay(void);


  /* The following intrinsics are primarily intended for internal use
     and may have peculiar semantics. */

  void klee_assume(uintptr_t condition);
  void klee_warning(const char *message);
  void klee_warning_once(const char *message);
  void klee_prefer_cex(void *object, uintptr_t condition);
  void klee_posix_prefer_cex(void *object, uintptr_t condition);
  void klee_mark_global(void *object);

  /* Return a possible constant value for the input expression. This
     allows programs to forcibly concretize values on their own. */
#define KLEE_GET_VALUE_PROTO(suffix, type)	type klee_get_value##suffix(type expr)

  KLEE_GET_VALUE_PROTO(f, float);
  KLEE_GET_VALUE_PROTO(d, double);
  KLEE_GET_VALUE_PROTO(l, long);
  KLEE_GET_VALUE_PROTO(ll, long long);
  KLEE_GET_VALUE_PROTO(_i32, int32_t);
  KLEE_GET_VALUE_PROTO(_i64, int64_t);

#undef KLEE_GET_VALUE_PROTO

  /* Ensure that memory in the range [address, address+size) is
     accessible to the program. If some byte in the range is not
     accessible an error will be generated and the state
     terminated. 

     The current implementation requires both address and size to be
     constants and that the range lie within a single object. */
  void klee_check_memory_access(const void *address, size_t size);

  /* Enable/disable forking. */
  void klee_set_forking(unsigned enable);

  /* Print stack trace. */
  void klee_stack_trace(void);

  /* Print range for given argument and tagged with name */
  void klee_print_range(const char * name, int arg );

  /* Open a merge */
  void klee_open_merge(void);

  /* Merge all paths of the state that went through klee_open_merge */
  void klee_close_merge(void);

  /* Get errno value of the current state */
  int klee_get_errno(void);

  /* Call tracing. Called from the function to trace, these record the call
     into the path's call path, which the klee tool writes out per completed
     path with --dump-call-traces: klee_trace_ret marks the function, the
     others describe its arguments, the memory they point to (and fields of
     it, by byte offset), and extra memory it accesses (klee_trace_extra_ptr).
     The value of a traced pointee is read when traced (TD_IN) and when the
     function returns (TD_OUT). Widths are in bytes. */
  typedef enum TracingDirection {
    TD_NONE = 0,
    TD_IN = 1,
    TD_OUT = 2,
    TD_BOTH = 3
  } TracingDirection;

  void klee_trace_ret(void);
  void klee_trace_param_u16(uint16_t param, const char *name);
  void klee_trace_param_i32(int32_t param, const char *name);
  void klee_trace_param_u32(uint32_t param, const char *name);
  void klee_trace_param_i64(int64_t param, const char *name);
  void klee_trace_param_u64(uint64_t param, const char *name);
  void klee_trace_param_ptr(void *ptr, int width, const char *name);
  void klee_trace_param_ptr_directed(void *ptr, int width, const char *name,
                                     TracingDirection td);
  void klee_trace_param_tagged_ptr(void *ptr, int width, const char *name,
                                   const char *type, TracingDirection td);
  void klee_trace_param_just_ptr(void *ptr, int width, const char *name);
  void klee_trace_param_ptr_field_directed(void *ptr, int offset, int width,
                                           const char *name,
                                           TracingDirection td);
  void klee_trace_param_ptr_field_arr_directed(void *ptr, int offset,
                                               int el_width, int count,
                                               const char *name,
                                               TracingDirection td);
  void klee_trace_param_ptr_nested_field_directed(void *ptr, int base_offset,
                                                  int offset, int width,
                                                  const char *name,
                                                  TracingDirection td);
  void klee_trace_param_ptr_nested_field_arr_directed(
      void *ptr, int base_offset, int offset, int el_width, int count,
      const char *name, TracingDirection td);
  void klee_trace_extra_ptr(void *ptr, int width, const char *name,
                            const char *type, TracingDirection td);
  void klee_trace_extra_ptr_field(void *ptr, int offset, int width,
                                  const char *name, TracingDirection td);
  void klee_trace_extra_ptr_field_arr(void *ptr, int offset, int el_width,
                                      int count, const char *name,
                                      TracingDirection td);
  void klee_trace_extra_ptr_nested_field(void *ptr, int base_offset,
                                         int offset, int width,
                                         const char *name,
                                         TracingDirection td);
  void klee_trace_extra_ptr_nested_field_arr(void *ptr, int base_offset,
                                             int offset, int el_width,
                                             int count, const char *name,
                                             TracingDirection td);

  /* Timed access: until klee_allow_access, a load or store on the object at
     ptr (the whole object: width is its size in bytes) is an error reported
     with the message. */
  void klee_forbid_access(void *ptr, int width, const char *message);
  void klee_allow_access(void *ptr, int width);

  /* Host files, read while executing: the program under test has no file
     system, but a model of a function that reads a file (its name concrete)
     can see what the file holds. The bytes written are concrete. A file that
     cannot be read ends the state with an error. */
  size_t klee_file_size(const char *path);
  /* Writes the file's first size bytes to buffer, which must hold them. */
  void klee_read_file(const char *path, void *buffer, size_t size);
#ifdef __cplusplus
}
#endif

#endif /* KLEE_H */
