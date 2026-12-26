/*
 RISC-V 32-bit intermediate code compiler
 Copyright (c) 2024-2026 Nikolay Pletnev
 MIT license

 c1rv32.h: RISC-V 32-bit intermediate code compiler classes declaration
*/


#pragma once

#include "../../common/source/c1.h"


#define RV32_USES_REG(REG_NAME) \
{ \
	rv32_save_reg(REG_NAME); \
	if(_used_regs != nullptr) \
	{ \
		_used_regs->insert(REG_NAME); \
	} \
}


class B1_ASM_OP_RV32: public B1_ASM_OP
{
public:
	mutable bool _parsed;
	mutable std::wstring _op;
	mutable std::vector<std::wstring> _args;


	B1_ASM_OP_RV32() = delete;

	B1_ASM_OP_RV32(AOT type, const std::wstring &data, const std::wstring &comment, bool is_volatile, bool is_inline)
	: B1_ASM_OP(type, data, comment, is_volatile, is_inline)
	, _parsed(false)
	{
	}

	bool Parse() const;
};

class C1RV32Compiler: public C1Compiler
{
protected:
	// is subroutine's or UDEF's stack
	bool _stack_sub;
	int32_t _stk_alloc_op_index;
	// reg. or local names
	//                    name\type       is reg. to save
	std::vector<std::pair<B1_TYPED_VALUE, bool>> _stack;
	//       reg. or local index in _stack
	std::map<std::wstring, int32_t> _stack_offset;

	// indexes of the current UDEF's string arguments
	std::vector<int32_t> _curr_udef_str_arg_indexes;

	std::vector<int32_t> _ret_indexes;

	// _cmp_active is set to true by a comparison operator, JT and JF statements use the variable, LA and LF statements do not change the variable, other statements set it to false
	bool _cmp_active;
	std::wstring _cmp_op;
	B1Types _cmp_type;
	std::wstring _cmp_reg1;
	std::wstring _cmp_reg2;

	bool _retval_active;
	B1Types _retval_type;

	// just created local string variables (no need to call __LIB_STR_RLS when assigning a value)
	std::set<std::wstring> _clear_locals;

	std::set<std::wstring> _allocated_arrays;

	bool _int_handler;
	std::map<int, std::wstring> _irq_handlers;

	std::vector<std::pair<const_iterator, std::map<std::wstring, std::wstring>>> _end_placement;

	//                   iterator        store arg   file id  line cnt
	std::list<std::tuple<const_iterator, B1_CMP_ARG, int32_t, int32_t>> _store_at;

	std::wstring _S0_reg;
	std::wstring _S1_reg;

	// a member variable to be shadowed with argument in some functions (at least, rv32_get_array_size)
	std::set<std::wstring> *_used_regs;

	bool prepare_asm_label_name(std::wstring &lname) const;
	C1_T_ERROR process_asm_cmd(const std::wstring &line) override;

	B1_ASM_OPS::iterator create_asm_op(B1_ASM_OPS &sec, B1_ASM_OPS::const_iterator where, AOT type, const std::wstring &lbl, bool is_volatile, bool is_inline) override;

	bool rv32_is_reg_to_save(const std::wstring &name) const;

	C1_T_ERROR rv32_stack_alloc(int32_t &index, bool reuse_freed = true);

	C1_T_ERROR rv32_local_alloc(const B1_TYPED_VALUE &name, bool empty);
	C1_T_ERROR rv32_local_free(const std::wstring &name, const std::wstring &reg_name = std::wstring());

	bool rv32_is_reg_saved(const std::wstring &reg_name);
	C1_T_ERROR rv32_save_reg(const std::wstring &reg_name);
	C1_T_ERROR rv32_restore_reg(const std::wstring &reg_name, B1_ASM_OPS::const_iterator where, const std::wstring &load_to = std::wstring());
	C1_T_ERROR rv32_restore_reg(const std::wstring &reg_name, const std::wstring &load_to = std::wstring());
	C1_T_ERROR rv32_restore_all_regs(B1_ASM_OPS::const_iterator where);
	C1_T_ERROR rv32_restore_all_regs();

	C1_T_ERROR rv32_push_reg(const std::wstring &reg_name, std::wstring &id, B1_ASM_OPS::const_iterator where);
	C1_T_ERROR rv32_push_reg(const std::wstring &reg_name, std::wstring &id);
	C1_T_ERROR rv32_pop_reg(const std::wstring &id, const std::wstring &reg_name, B1_ASM_OPS::const_iterator where);
	C1_T_ERROR rv32_pop_reg(const std::wstring &id, const std::wstring &reg_name);

	C1_T_ERROR rv32_get_array_size(const B1_CMP_VAR &var, int32_t size1, const std::wstring &res_reg, bool use_S1_reg, std::set<std::wstring> *_used_regs = nullptr);
	C1_T_ERROR rv32_st_gf(const B1_CMP_VAR &var, bool is_ma);
	C1_T_ERROR rv32_cvt_to_string(const B1Types type_from, const std::wstring &reg, bool copy_string);
	C1_T_ERROR rv32_cvt_num_types(const B1Types type_to, const std::wstring &reg);
	C1_T_ERROR rv32_load_from_stack(int32_t offset, const B1Types init_type, const B1Types req_type, LVT req_valtype, LVT &rvt, std::wstring &rv, bool copy_string);
	// when calling rv32_load with req_valtype = LVT::LVT_REG, res_val should be assigned with desired register name
	C1_T_ERROR rv32_load(const B1_TYPED_VALUE &tv, const B1Types req_type, LVT req_valtype, std::wstring &res_val, LVT *res_valtype = nullptr, bool *volatile_var = nullptr, bool copy_string = true);
	C1_T_ERROR rv32_arr_alloc_def(const B1_CMP_VAR &var);
	C1_T_ERROR rv32_arr_offset(const B1_CMP_ARG &arg, bool &imm_offset, int32_t &offset, const std::wstring &reg);
	C1_T_ERROR rv32_load_fn_args(const B1_CMP_FN *fn, const B1_CMP_ARG &arg);
	// when calling rv32_load with req_valtype = LVT::LVT_REG, res_val should be assigned with desired register name
	C1_T_ERROR rv32_load(const B1_CMP_ARG &arg, const B1Types req_type, LVT req_valtype, std::wstring &res_val, LVT *res_valtype = nullptr, bool *volatile_var = nullptr);
	C1_T_ERROR rv32_init_array(const B1_CMP_CMD &cmd, const B1_CMP_VAR &var, std::wstring &res_reg, bool use_S1_reg);
	C1_T_ERROR rv32_st_ga(const B1_CMP_CMD &cmd, const B1_CMP_VAR &var);
	C1_T_ERROR rv32_store(const B1_TYPED_VALUE &tv, const std::wstring &reg);
	C1_T_ERROR rv32_store(const B1_CMP_ARG &arg, const std::wstring &reg);
	C1_T_ERROR rv32_assign(const B1_CMP_CMD &cmd, bool omit_zero_init);
	C1_T_ERROR rv32_un_op(const B1_CMP_CMD &cmd, bool omit_zero_init);
	C1_T_ERROR rv32_add_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_mul_op_M_ext(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_mul_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_bit_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_shift_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_num_cmp_op_tst_zero_imm(const B1_CMP_ARG &arg, B1Types com_type, LVT req_valtype, std::wstring &reg);
	C1_T_ERROR rv32_num_cmp_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_str_cmp_op(const B1_CMP_CMD &cmd);
	C1_T_ERROR rv32_load_ptr(const B1_CMP_ARG &first, const B1_CMP_ARG &count);
	C1_T_ERROR rv32_write_ioctl_fn(const B1_CMP_ARG &arg, const std::wstring &ret_reg);
	C1_T_ERROR rv32_write_ioctl(iterator &cmd_it);

	C1_T_ERROR rv32_ret_stmt(int32_t ret_op_index, const std::wstring &ret_label_name, bool is_last);
	C1_T_ERROR rv32_init_stack(bool is_sub_next);

	C1_T_ERROR rv32_write_read(iterator &cmd_it);

	std::wstring ROM_string_representation(int32_t str_len, const std::wstring &str) const override;

	C1_T_ERROR add_data_def(const std::wstring &name, const std::wstring &asmtype, int32_t rep, bool is_volatile) override;
	C1_T_ERROR write_code_sec(bool code_init) override;


public:
	C1RV32Compiler() = delete;
	C1RV32Compiler(bool out_src_lines, bool opt_nocheck);
	virtual ~C1RV32Compiler();

	C1_T_ERROR WriteCodeInitBegin();
	C1_T_ERROR WriteCodeInitEnd();

	C1_T_ERROR WriteDATInit();

	C1_T_ERROR Optimize1(bool &changed);
};
