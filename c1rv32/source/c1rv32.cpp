/*
 RISC-V 32-bit intermediate code compiler
 Copyright (c) 2024-2026 Nikolay Pletnev
 MIT license

 c1rv32.cpp: RISC-V 32-bit intermediate code compiler
*/


#include <clocale>
#include <cstring>

#include "../../common/source/trgsel.h"
#include "../../common/source/version.h"
#include "../../common/source/gitrev.h"

#include "c1rv32.h"


static const char *version = B1_CMP_VERSION;


RV32Settings global_settings;
Settings &_global_settings = global_settings;


const std::map<std::wstring, std::wstring> _global_regs(
{
	{L"X0", L"ZERO"}, {L"X1", L"RA"}, {L"X2", L"SP"}, {L"X3", L"GP"}, {L"X4", L"TP"}, {L"X5", L"T0"}, {L"X6", L"T1"}, {L"X7", L"T2"}, {L"X8", L"S0"}, {L"X9", L"S1"}, {L"X10", L"A0"}, {L"X11", L"A1"}, {L"X12", L"A2"}, {L"X13", L"A3"}, {L"X14", L"A4"}, {L"X15", L"A5"},
	{L"X16", L"A6"}, {L"X17", L"A7"}, {L"X18", L"S2"}, {L"X19", L"S3"}, {L"X20", L"S4"}, {L"X21", L"S5"}, {L"X22", L"S6"}, {L"X23", L"S7"}, {L"X24", L"S8"}, {L"X25", L"S9"}, {L"X26", L"S10"}, {L"X27", L"S11"}, {L"X28", L"T3"}, {L"X29", L"T4"}, {L"X30", L"T5"}, {L"X31", L"T6"},
	{L"ZERO", L"ZERO"}, {L"RA", L"RA"}, {L"SP", L"SP"}, {L"GP", L"GP"}, {L"TP", L"TP"}, {L"T0", L"T0"}, {L"T1", L"T1"}, {L"T2", L"T2"}, {L"S0", L"S0"}, {L"FP", L"S0"}, {L"S1", L"S1"}, {L"A0", L"A0"}, {L"A1", L"A1"}, {L"A2", L"A2"}, {L"A3", L"A3"}, {L"A4", L"A4"}, {L"A5", L"A5"},
	{L"A6", L"A6"}, {L"A7", L"A7"}, {L"S2", L"S2"}, {L"S3", L"S3"}, {L"S4", L"S4"}, {L"S5", L"S5"}, {L"S6", L"S6"}, {L"S7", L"S7"}, {L"S8", L"S8"}, {L"S9", L"S9"}, {L"S10", L"S10"}, {L"S11", L"S1"}, {L"T3", L"T3"}, {L"T4", L"T4"}, {L"T5", L"T5"}, {L"T6", L"T6"}
});


bool B1_ASM_OP_RV32::Parse() const
{
	const static std::vector<wchar_t> dels({ L',', L'(' });

	if(!_parsed)
	{
		auto data = Utils::str_trim(_data);

		if(_type == AOT::AOT_LABEL)
		{
			_op = data;
			_parsed = true;
		}
		else
		if(_type == AOT::AOT_DATA)
		{
			// no need of parsing data defintion at the moment
		}
		else
		if(_type == AOT::AOT_OP)
		{
			std::wstring op;
			std::vector<std::wstring> args;

			auto pos = data.find_first_of(L" ;\t");
			if(pos == std::wstring::npos)
			{
				op = data;
			}
			else
			{
				op = data.substr(0, pos);

				data = data.substr(pos + 1);
				pos = data.find(L';');
				if(pos != std::wstring::npos)
				{
					data = data.substr(0, pos);
				}
				data = Utils::str_trim(data);

				std::vector<std::wstring> argparts;
				Utils::str_split(data, dels, argparts, true);
				std::wstring arg;

				for(const auto &ap: argparts)
				{
					auto s = Utils::str_trim(ap);

					if(s == L"," || s == L"(")
					{
						arg = s;
						continue;
					}
					else
					if(!arg.empty())
					{
						if(arg == L"(")
						{
							s.erase(s.length() - 1, 1);
						}
					}

					args.push_back(Utils::str_delspaces(s));
					arg.clear();

					auto r = _global_regs.find(args.back());
					if(r != _global_regs.cend())
					{
						args.back() = r->second;
					}
				}
			}

			_op = op;
			_args = args;
			_parsed = true;
		}
	}

	return _parsed;
}

bool C1RV32Compiler::prepare_asm_label_name(std::wstring &lname) const
{
	const auto clname = Utils::str_trim(lname);

	if(!check_label_name(clname))
	{
		return false;
	}

	if(_global_regs.find(clname) != _global_regs.cend())
	{
		return false;
	}

	int32_t n;
	if(Utils::str2int32(clname, n) == B1_RES_OK)
	{
		return false;
	}

	if(Utils::check_const_name(clname))
	{
		return false;
	}

	lname = add_namespace(clname);

	return true;
}

C1_T_ERROR C1RV32Compiler::process_asm_cmd(const std::wstring &line)
{
	if(!line.empty())
	{
		size_t offset = 0, prev_off;
		std::wstring cmd;
		int lbl_off = -1;
		bool is_call = false;

		// get opcode
		cmd = get_next_value(line, L" \t\r\n;", offset);

		if(cmd == L"J" || cmd == L"C.J" || cmd == L"I32.J")
		{
			lbl_off = 0;
		}
		else
		if(cmd == L"CALL" || cmd == L"C.JAL" || cmd == L"I32.CALL")
		{
			lbl_off = 0;
			is_call = true;
		}
		else
		if(cmd == L"JAL" || cmd == L"I32.JAL")
		{
			lbl_off = 1;
			is_call = true;
		}
		else
		if(cmd == L"C.BEQZ" || cmd == L"C.BNEZ")
		{
			lbl_off = 1;
		}
		/*else
		if(	cmd == L"LUI" || cmd == L"AUIPC" || cmd == L"LA" || cmd == L"LI" || cmd == L"LB" || cmd == L"LH" || cmd == L"LW" || cmd == L"LBU" || cmd == L"LHU" || cmd == L"SB" || cmd == L"SH" || cmd == L"SW" ||
			cmd == L"C.LUI" || cmd == L"C.LI" || cmd == L"C.ADDI")
		{
			lbl_off = 1;
		}
		else
		if(cmd == L"ADDI")
		{
			lbl_off = 2;
		}*/
		else
		if(	cmd == L"BEQ" || cmd == L"BNE" || cmd == L"BLT" || cmd == L"BGE" || cmd == L"BLTU" || cmd == L"BGEU" ||
			cmd == L"I32.BEQ" || cmd == L"I32.BNE" || cmd == L"I32.BLT" || cmd == L"I32.BGE" || cmd == L"I32.BLTU" || cmd == L"I32.BGEU")
		{
			lbl_off = 2;
		}

		if(lbl_off < 0)
		{
			_asm_stmt_it->args.push_back(B1_CMP_ARG(line));
			return C1_T_ERROR::C1_RES_OK;
		}

		std::vector<std::tuple<std::wstring, size_t, bool>> args;
		if(offset != std::wstring::npos && line[offset] != L';')
		{
			prev_off = offset;
			cmd = get_next_value(line, L",;", offset);
			args.push_back(std::make_tuple(cmd, prev_off, false));

			if(offset != line.npos && line[offset] != L';')
			{
				prev_off = offset;
				cmd = get_next_value(line, L"(,;", offset);
				args.push_back(std::make_tuple(cmd, prev_off, false));

				if(offset != line.npos && line[offset] != L';')
				{
					prev_off = offset;
					bool brackets = (line[prev_off - 1] == L'(');
					cmd = get_next_value(line, brackets ? L")" : L";", offset);
					args.push_back(std::make_tuple(cmd, prev_off, brackets));
				}
			}
		}

		auto new_line = line;

		for(int a = args.size() - 1; a >= 0; a--)
		{
			if(lbl_off == a)
			{
				cmd = std::get<0>(args[a]);
				auto len = cmd.length();
				if(!cmd.empty() && prepare_asm_label_name(cmd))
				{
					new_line = std::wstring(new_line.cbegin(), new_line.cbegin() + std::get<1>(args[a])) + ((std::get<2>(args[a]) || a == 0 ? L"" : L" ")) + cmd + new_line.substr(std::get<1>(args[a]) + len);
					_req_symbols.insert(cmd);
					if(is_call)
					{
						_sub_entry_labels.insert(cmd);
					}
				}
			}
		}

		_asm_stmt_it->args.push_back(B1_CMP_ARG(new_line));
	}

	return C1_T_ERROR::C1_RES_OK;
}

B1_ASM_OPS::iterator C1RV32Compiler::create_asm_op(B1_ASM_OPS &sec, B1_ASM_OPS::const_iterator where, AOT type, const std::wstring &lbl, bool is_volatile, bool is_inline)
{
	return sec.emplace(where, new B1_ASM_OP_RV32(type, lbl, _comment, is_volatile, is_inline));
}

// the method does not respect initial variables order
C1_T_ERROR C1RV32Compiler::add_data_def(const std::wstring &name, const std::wstring &asmtype, int32_t rep, bool is_volatile)
{
	static auto vars4 = _data_sec.cend();
	static auto vars2 = _data_sec.cend();
	static std::set<std::wstring> all_vars;

	if(all_vars.find(name) != all_vars.cend())
	{
		return C1_T_ERROR::C1_RES_OK;
	}

	auto where = _data_sec.cend();
	bool v4 = false;
	bool v2 = false;

	// LONG and STRING variables and non-static arrays of any type
	if(asmtype == L"DD")
	{
		if(vars4 == _data_sec.end())
		{
			where = _data_sec.cbegin();
		}
		else
		{
			where = std::next(vars4);
		}
		v4 = true;
	}
	else
	// INT and WORD variables and static arrays
	if(asmtype == L"DW")
	{
		if(vars2 == _data_sec.end())
		{
			if(vars4 == _data_sec.end())
			{
				where = _data_sec.cbegin();
			}
			else
			{
				where = std::next(vars4);
			}
		}
		else
		{
			where = std::next(vars2);
		}
		v2 = true;
	}
	// BYTE variables and static arrays
	else
	{
		where = _data_sec.cend();
	}

	where = std::next(add_lbl(_data_sec, where, name, is_volatile));
	where = add_data(_data_sec, where, asmtype + (rep == 1 ? std::wstring() : L" (" + std::to_wstring(rep) + L")"), is_volatile);
	if(v4)
	{
		vars4 = where;
	}
	else
	if(v2)
	{
		vars2 = where;
	}

	all_vars.insert(name);
	_all_symbols.insert(name);

	return C1_T_ERROR::C1_RES_OK;
}

// returns true for names of registers that must be saved by functions (S0..S11 registers, A1..A7 registers, RA, TP, GP registers)
bool C1RV32Compiler::rv32_is_reg_to_save(const std::wstring &name) const
{
	auto r = _global_regs.find(name);
	if(r == _global_regs.cend())
	{
		return false;
	}

	return (r->second[0] == L'S' || (r->second[0] == L'A' && r->second[1] != L'0') || r->second == L"RA" || r->second == L"TP" || r->second == L"GP");
}

// an aux. function
C1_T_ERROR C1RV32Compiler::rv32_stack_alloc(int32_t &index, bool reuse_freed /*= true*/)
{
	if(reuse_freed)
	{
		for(auto i = 0; i < _stack.size(); i++)
		{
			if(_stack[i].first.value.empty())
			{
				_stack[i].second = false;
				index = i;
				return C1_T_ERROR::C1_RES_OK;
			}
		}
	}

	_stack.push_back(std::make_pair(B1_TYPED_VALUE(), false));
	index = _stack.size() - 1;

	return C1_T_ERROR::C1_RES_OK;
}

// reserves stack memory for local variable
C1_T_ERROR C1RV32Compiler::rv32_local_alloc(const B1_TYPED_VALUE &local, bool empty)
{
	int index = -1;

	auto err = rv32_stack_alloc(index);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	_stack[index] = std::make_pair(local, false);
	_stack_offset[local.value] = index;

	if(empty)
	{
		add_op(*_curr_code_sec, L"SW ZERO, " + std::to_wstring(index * 4) + L"(SP)", false);
	}

	return C1_T_ERROR::C1_RES_OK;
}

// frees stack memory used by local variable, copies the variable's value into a register speified with reg_name (is the name is not an empty string)
C1_T_ERROR C1RV32Compiler::rv32_local_free(const std::wstring &name, const std::wstring &reg_name /*= std::wstring()*/)
{
	auto li = _stack_offset.find(name);
	if(!reg_name.empty())
	{
		add_op(*_curr_code_sec, L"LW " + reg_name + L", " + std::to_wstring(li->second * 4) + L"(SP)", false);
	}
	_stack[li->second].first.clear();
	_stack[li->second].second = false;
	_stack_offset.erase(li);
	return C1_T_ERROR::C1_RES_OK;
}

// returns true if the specified register is already saved or if it can be used without saving
bool C1RV32Compiler::rv32_is_reg_saved(const std::wstring &reg_name)
{
	if(!_stack_sub)
	{
		return true;
	}

	if(rv32_is_reg_to_save(reg_name) && _stack_offset.find(reg_name) != _stack_offset.cend())
	{
		return true;
	}

	return false;
}

// marks register for being saved (e.g. in a function prologue code)
C1_T_ERROR C1RV32Compiler::rv32_save_reg(const std::wstring &reg_name)
{
	if(_stack_sub && rv32_is_reg_to_save(reg_name) && _stack_offset.find(reg_name) == _stack_offset.cend())
	{
		int index = -1;

		// specify reuse_freed = false for locals not to overwrite saved register values
		auto err = rv32_stack_alloc(index, false);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}

		_stack[index] = std::make_pair(reg_name, true);
		_stack_offset[reg_name] = index;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// restores register value previously saved with rv32_save_reg call
C1_T_ERROR C1RV32Compiler::rv32_restore_reg(const std::wstring &reg_name, B1_ASM_OPS::const_iterator where, const std::wstring &load_to /*= std::wstring()*/)
{
	if(_stack_sub && rv32_is_reg_to_save(reg_name))
	{
		auto &dst_reg = load_to.empty() ? reg_name : load_to;

		auto ri = _stack_offset.find(reg_name);

		if(ri == _stack_offset.cend())
		{
			if(dst_reg != reg_name)
			{
				add_op(*_curr_code_sec, where, L"MV " + dst_reg + L", " + reg_name, false);
			}
		}
		else
		{
			add_op(*_curr_code_sec, where, L"LW " + dst_reg + L", " + std::to_wstring(ri->second * 4) + L"(SP)", false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_restore_reg(const std::wstring &reg_name, const std::wstring &load_to /*= std::wstring()*/)
{
	return rv32_restore_reg(reg_name, _curr_code_sec->cend(), load_to);
}

// restores all saved registers (for function epilogue code)
C1_T_ERROR C1RV32Compiler::rv32_restore_all_regs(B1_ASM_OPS::const_iterator where)
{
	if(_stack_sub)
	{
		for(auto &si: _stack)
		{
			if(rv32_is_reg_to_save(si.first.value))
			{
				auto ri = _stack_offset.find(si.first.value);
				add_op(*_curr_code_sec, where, L"LW " + si.first.value + L", " + std::to_wstring(ri->second * 4) + L"(SP)", false);
			}
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_restore_all_regs()
{
	return rv32_restore_all_regs(_curr_code_sec->cend());
}

C1_T_ERROR C1RV32Compiler::rv32_push_reg(const std::wstring &reg_name, std::wstring &id, B1_ASM_OPS::const_iterator where)
{
	int index = -1;

	auto err = rv32_stack_alloc(index);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	id = reg_name + L"_" + std::to_wstring(index);
	_stack[index] = std::make_pair(id, false);
	_stack_offset[id] = index;
	add_op(*_curr_code_sec, where, L"SW " + reg_name + L", " + std::to_wstring(index * 4) + L"(SP)", false);

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_push_reg(const std::wstring &reg_name, std::wstring &id)
{
	return rv32_push_reg(reg_name, id, _curr_code_sec->cend());
}

C1_T_ERROR C1RV32Compiler::rv32_pop_reg(const std::wstring &id, const std::wstring &reg_name, B1_ASM_OPS::const_iterator where)
{
	auto ri = _stack_offset.find(id);
	add_op(*_curr_code_sec, where, L"LW " + reg_name + L", " + std::to_wstring(ri->second * 4) + L"(SP)", false);
	_stack[ri->second].first.clear();
	_stack[ri->second].second = false;
	_stack_offset.erase(ri);
	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_pop_reg(const std::wstring &id, const std::wstring &reg_name)
{
	return rv32_pop_reg(id, reg_name, _curr_code_sec->cend());
}

// loads size (in bytes) of allocated array in a register
// if use_S1_reg == true the function supposes that the array variables address is alread stored in _S1_reg
C1_T_ERROR C1RV32Compiler::rv32_get_array_size(const B1_CMP_VAR &var, int32_t size1, const std::wstring &res_reg, bool use_S1_reg, std::set<std::wstring> *_used_regs /*= nullptr*/)
{
	if(var.fixed_size)
	{
		int32_t arr_size = 1;

		for(int32_t i = 0; i < var.dim_num; i++)
		{
			arr_size *= (var.dims[i * 2 + 1] - var.dims[i * 2] + 1);
		}

		arr_size *= size1;

		add_op(*_curr_code_sec, L"LI " + res_reg + L", " + Utils::str_tohex32(arr_size), false);
	}
	else
	if(var.dim_num == 1)
	{
		if(use_S1_reg)
		{
			add_op(*_curr_code_sec, L"LW " + res_reg + L", 0x8(" + _S1_reg + L")", false);
		}
		else
		{
			_req_symbols.insert(var.name);
			add_op(*_curr_code_sec, L"LW " + res_reg + L", " + var.name + L" + 0x8", false);
		}

		if(size1 == 2)
		{
			add_op(*_curr_code_sec, L"SLLI " + res_reg + L", " + res_reg + L", 1", false);
		}
		else
		if(size1 == 4)
		{
			add_op(*_curr_code_sec, L"SLLI " + res_reg + L", " + res_reg + L", 2", false);
		}
	}
	else
	{
		RV32_USES_REG(L"A1");
		if(!_global_settings.GetMultiplication())
		{
			RV32_USES_REG(L"A2");
			RV32_USES_REG(L"RA");
		}

		if(use_S1_reg)
		{
			add_op(*_curr_code_sec, L"LW A1, 0x8(" + _S1_reg + L")", false);
		}
		else
		{
			_req_symbols.insert(var.name);
			add_op(*_curr_code_sec, L"LW A1, " + var.name + L" + 0x8", false);
		}

		for(int32_t i = 1; i < var.dim_num; i++)
		{
			if(_global_settings.GetMultiplication())
			{
				if(use_S1_reg)
				{
					add_op(*_curr_code_sec, L"LW A0, " + Utils::str_tohex32(4 + 8 * i + 4) + L"(" + _S1_reg + L")", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LW A0, " + var.name + L" + " + Utils::str_tohex32(4 + 8 * i + 4), false);
				}

				if(i == var.dim_num - 1)
				{
					add_op(*_curr_code_sec, L"MUL A0, A1, A0", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"MUL A1, A1, A0", false);
				}
			}
			else
			{
				if(use_S1_reg)
				{
					add_op(*_curr_code_sec, L"LW A2, " + Utils::str_tohex32(4 + 8 * i + 4) + L"(" + _S1_reg + L")", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LW A2, " + var.name + L" + " + Utils::str_tohex32(4 + 8 * i + 4), false);
				}

				add_call_op(L"__LIB_COM_MUL");
				if(i != var.dim_num - 1)
				{
					add_op(*_curr_code_sec, L"MV A1, A0", false);
				}
			}
		}

		if(size1 == 1)
		{
			if(res_reg != L"A0")
			{
				add_op(*_curr_code_sec, L"MV " + res_reg + L", A0", false);
			}
		}
		else
		if(size1 == 2)
		{
			add_op(*_curr_code_sec, L"SLLI " + res_reg + L", A0, 1", false);
		}
		else
		if(size1 == 4)
		{
			add_op(*_curr_code_sec, L"SLLI " + res_reg + L", A0, 2", false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_st_gf(const B1_CMP_VAR &var, bool is_ma)
{
	int32_t size1;

	if(!B1CUtils::get_asm_type(var.type, nullptr, &size1))
	{
		return C1_T_ERROR::C1_RES_EINVTYPNAME;
	}

	if(!is_ma)
	{
		_req_symbols.insert(var.name);
	}

	const std::wstring v = is_ma ? (var.use_symbol ? var.symbol : std::to_wstring(var.address)) : (var.use_symbol ? var.symbol : var.name);

	if(var.dim_num == 0)
	{
		// simple variable
		if(size1 == 1)
		{
			// BYTE type
			add_op(*_curr_code_sec, L"SB ZERO, " + v, var.is_volatile);
		}
		else
		if(size1 == 2)
		{
			// INT or WORD type
			add_op(*_curr_code_sec, L"SH ZERO, " + v, var.is_volatile);
		}
		else
		{
			// LONG or STRING
			if(var.type == B1Types::B1T_STRING)
			{
				RV32_USES_REG(L"A1");
				RV32_USES_REG(L"RA");

				// release string
				add_op(*_curr_code_sec, L"LW A1, " + v, var.is_volatile);
				add_call_op(L"__LIB_STR_RLS", var.is_volatile);
			}
			add_op(*_curr_code_sec, L"SW ZERO, " + v, var.is_volatile);
		}
	}
	else
	{
		RV32_USES_REG(L"A1");

		// array
		const auto label = is_ma ? std::wstring() : emit_label(true);

		if(is_ma)
		{
			add_op(*_curr_code_sec, L"LI A1, " + v, false);
		}
		else
		{
			add_op(*_curr_code_sec, L"LW A1, " + v, var.is_volatile);
			// check if the array is allocated
			add_op(*_curr_code_sec, L"BEQ ZERO, A1, " + label, false);
			_req_symbols.insert(label);
		}

		if(is_ma || var.type == B1Types::B1T_STRING)
		{
			RV32_USES_REG(L"A2");

			std::set<std::wstring> used_regs;

			auto err = rv32_get_array_size(var, size1, L"A2", false, &used_regs);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			if(!is_ma && used_regs.find(L"A1") != used_regs.cend())
			{
				// A1 register was overwritten by rv32_get_array_size() call
				add_op(*_curr_code_sec, L"LW A1, " + v, var.is_volatile);
			}
		}

		RV32_USES_REG(L"RA");

		if(var.type == B1Types::B1T_STRING)
		{
			// A1 - address, A2 - size
			add_call_op(L"__LIB_STR_ARR_DAT_RLS");
		}

		if(is_ma)
		{
			RV32_USES_REG(L"A3");

			add_op(*_curr_code_sec, L"LI A3, 0", false);
			// A1 - address, A2 - size, A3 - byte to write
			add_call_op(L"__LIB_MEM_SET");
		}
		else
		{
			// A1 - address
			add_call_op(L"__LIB_MEM_FRE");
			add_op(*_curr_code_sec, L"SW ZERO, " + v, var.is_volatile);
		}

		if(!is_ma)
		{
			add_lbl(*_curr_code_sec, _curr_code_sec->cend(), label, false);
			_all_symbols.insert(label);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_cvt_to_string(const B1Types type_from, const std::wstring &reg, bool copy_string)
{
	if(type_from == B1Types::B1T_STRING)
	{
		if(copy_string)
		{
			RV32_USES_REG(L"RA");

			// STRING variable, copy value
			if(reg != L"A1")
			{
				RV32_USES_REG(L"A1");
				add_op(*_curr_code_sec, L"MV A1, " + reg, false);
			}

			add_call_op(L"__LIB_STR_CPY");

			if(reg != L"A0")
			{
				add_op(*_curr_code_sec, L"MV " + reg + L", A0", false);
			}
		}
	}
	else
	{
		RV32_USES_REG(L"RA");

		if(reg != L"A1")
		{
			RV32_USES_REG(L"A1");
			add_op(*_curr_code_sec, L"MV A1, " + reg, false);
		}

		add_call_op(L"__LIB_STR_STR");

		if(reg != L"A0")
		{
			add_op(*_curr_code_sec, L"MV " + reg + L", A0", false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_cvt_num_types(const B1Types type_to, const std::wstring &reg)
{
	if(type_to == B1Types::B1T_BYTE)
	{
		add_op(*_curr_code_sec, L"ANDI " + reg + L", " + reg + L", 0xFF", false);
	}
	else
	if(type_to == B1Types::B1T_INT)
	{
		add_op(*_curr_code_sec, L"SLLI " + reg + L", " + reg + L", 16", false);
		add_op(*_curr_code_sec, L"SRAI " + reg + L", " + reg + L", 16", false);
	}
	else
	if(type_to == B1Types::B1T_WORD)
	{
		add_op(*_curr_code_sec, L"SLLI " + reg + L", " + reg + L", 16", false);
		add_op(*_curr_code_sec, L"SRLI " + reg + L", " + reg + L", 16", false);
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_load_from_stack(int32_t offset, const B1Types init_type, const B1Types req_type, LVT req_valtype, LVT &rvt, std::wstring &rv, bool copy_string)
{
	// for SW/LW instructions upper offset limit is 2047
	if(offset < 0 || offset > 2044)
	{
		return C1_T_ERROR::C1_RES_ESTCKOVF;
	}

	if ((req_valtype & LVT::LVT_STKREF) && (init_type != B1Types::B1T_STRING) && (
			(init_type == req_type) ||
			(init_type == B1Types::B1T_LONG && (req_type == B1Types::B1T_INT || req_type == B1Types::B1T_WORD || req_type == B1Types::B1T_BYTE)) ||
			((init_type == B1Types::B1T_INT || init_type == B1Types::B1T_WORD) && req_type == B1Types::B1T_BYTE)
			)
		)
	{
		rvt = LVT::LVT_STKREF;
		rv = Utils::str_tohex32(offset);
	}
	else
	if(req_valtype & LVT::LVT_REG)
	{
		if(init_type == B1Types::B1T_STRING && req_type != B1Types::B1T_STRING)
		{
			return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
		}

		rvt = LVT::LVT_REG;

		const std::wstring inst =	(init_type == B1Types::B1T_BYTE || req_type == B1Types::B1T_BYTE) ? L"LBU" :
									((init_type == B1Types::B1T_INT && req_type != B1Types::B1T_WORD) || (init_type == B1Types::B1T_WORD && req_type == B1Types::B1T_INT)) ? L"LH" :
									((init_type == B1Types::B1T_WORD && req_type != B1Types::B1T_INT) || (init_type == B1Types::B1T_INT && req_type == B1Types::B1T_WORD)) ? L"LHU" : L"LW";

		add_op(*_curr_code_sec, inst + L" " + rv + L", " + Utils::str_tohex32(offset) + L"(SP)", false);

		if(req_type == B1Types::B1T_STRING)
		{
			// convert loaded numeric value to string or increase loaded string usage counter
			auto err = rv32_cvt_to_string(init_type, rv, copy_string);
			if (err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}
	}
	else
	{
		return C1_T_ERROR::C1_RES_EINTERR;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// copy_string parameter is valid for variable, local variable or function argument
C1_T_ERROR C1RV32Compiler::rv32_load(const B1_TYPED_VALUE &tv, const B1Types req_type, LVT req_valtype, std::wstring &res_val, LVT *res_valtype /*= nullptr*/, bool *volatile_var /*= nullptr*/, bool copy_string /*= true*/)
{
	LVT rvt;
	auto init_type = tv.type;

	if(volatile_var != nullptr)
	{
		*volatile_var = false;
	}

	if(B1CUtils::is_imm_val(tv.value) || Utils::check_const_name(tv.value))
	{
		// imm. value
		if(init_type != B1Types::B1T_STRING)
		{
			// numeric value
			std::wstring val = tv.value;
			bool cvt_value = true;

			if(B1CUtils::is_imm_val(tv.value))
			{
				// correct the value according to its type
				int32_t n = 0;
				auto err = Utils::str2int32(val, n);
				if(err != B1_RES_OK)
				{
					return static_cast<C1_T_ERROR>(err);
				}

				auto n1 = n;
				Utils::correct_int_value(n1, init_type);
				if(req_type != B1Types::B1T_STRING)
				{
					Utils::correct_int_value(n1, req_type);
				}
				if(n1 != n)
				{
					val = std::to_wstring(n1);
				}

				cvt_value = false;
			}

			if((req_valtype & LVT::LVT_IMMVAL) && req_type != B1Types::B1T_STRING)
			{
				rvt = LVT::LVT_IMMVAL;
				res_val = val;
			}
			else
			if(req_valtype & LVT::LVT_REG)
			{
				rvt = LVT::LVT_REG;

				add_op(*_curr_code_sec, L"LI " + res_val + L", " + val, false);
				if(cvt_value)
				{
					rv32_cvt_num_types(init_type, res_val);
					if(req_type != B1Types::B1T_STRING)
					{
						rv32_cvt_num_types(req_type, res_val);
					}
				}
			}
			else
			{
				return C1_T_ERROR::C1_RES_EINTERR;
			}
		}
		else
		{
			// string value
			if(req_type != B1Types::B1T_STRING)
			{
				return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
			}

			if(req_valtype & LVT::LVT_IMMVAL)
			{
				rvt = LVT::LVT_IMMVAL;
				res_val = std::get<0>(_str_labels[tv.value]);
				_req_symbols.insert(std::get<0>(_str_labels[tv.value]));
			}
			else
			if(req_valtype & LVT::LVT_REG)
			{
				rvt = LVT::LVT_REG;
				add_op(*_curr_code_sec, L"LA " + res_val + L", " + std::get<0>(_str_labels[tv.value]), false);
				_req_symbols.insert(std::get<0>(_str_labels[tv.value]));
			}
			else
			{
				return C1_T_ERROR::C1_RES_EINTERR;
			}
		}

		if(rvt == LVT::LVT_REG)
		{
			if(req_type == B1Types::B1T_STRING)
			{
				// use rv32_cvt_to_string() call to convert numeric value to string
				auto err = rv32_cvt_to_string(init_type, res_val, false);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
		}
	}
	else
	if(_locals.find(tv.value) != _locals.end())
	{
		// local variable
		int32_t offset = _stack_offset.find(tv.value)->second * 4;

		auto err = rv32_load_from_stack(offset, init_type, req_type, req_valtype, rvt, res_val, copy_string);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}
	else
	if(B1CUtils::is_fn_arg(tv.value))
	{
		int arg_num = B1CUtils::get_fn_arg_index(tv.value);
		const std::wstring arg_reg = L"A" + std::to_wstring(arg_num + 1);

		if(!_stack_sub)
		{
			return C1_T_ERROR::C1_RES_EINTERR;
		}

		if((req_valtype & LVT::LVT_REGARG) && init_type != B1Types::B1T_STRING && req_type != B1Types::B1T_STRING && init_type == req_type)
		{
			rvt = LVT::LVT_REGARG;
			res_val = arg_reg;
			auto err = rv32_restore_reg(arg_reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}
		else
		if(req_valtype & LVT::LVT_REG)
		{
			rvt = LVT::LVT_REG;
			
			auto err = rv32_restore_reg(arg_reg, res_val);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}
		else
		{
			return C1_T_ERROR::C1_RES_EINTERR;
		}

		if(rvt == LVT::LVT_REG)
		{
			if(req_type == B1Types::B1T_STRING)
			{
				auto err = rv32_cvt_to_string(init_type, res_val, copy_string);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			if(init_type != req_type && init_type != B1Types::B1T_BYTE)
			{
				rv32_cvt_num_types(req_type, res_val);
			}
		}
	}
	else
	{
		auto fn = get_fn(tv);

		if(fn == nullptr)
		{
			// simple variable
			auto var = _mem_areas.find(tv.value);
			bool is_ma = var != _mem_areas.end();
			if(!is_ma)
			{
				var = _vars.find(tv.value);
			}
			bool is_volatile = var->second.is_volatile;

			const auto symbol = is_ma ?
				(var->second.use_symbol ? var->second.symbol : std::to_wstring(var->second.address)) :
				(var->second.use_symbol ? var->second.symbol : tv.value);

			if(!is_ma)
			{
				_req_symbols.insert(tv.value);
			}

			if(volatile_var != nullptr)
			{
				*volatile_var = is_volatile;
			}

			bool mem_ref_ok = (init_type != B1Types::B1T_STRING) && (req_type != B1Types::B1T_STRING) && (
				init_type == req_type || init_type == B1Types::B1T_LONG || /*(init_type == B1Types::B1T_INT && req_type == B1Types::B1T_WORD) || (init_type == B1Types::B1T_WORD && req_type == B1Types::B1T_INT) ||*/
				((init_type == B1Types::B1T_INT || init_type == B1Types::B1T_WORD) && req_type == B1Types::B1T_BYTE)
				);

			if((req_valtype & LVT::LVT_MEMREF) && mem_ref_ok)
			{
				rvt = LVT::LVT_MEMREF;
				res_val = symbol;
			}
			else
			if(req_valtype & LVT::LVT_REG)
			{
				rvt = LVT::LVT_REG;

				const std::wstring inst =	(init_type == B1Types::B1T_BYTE || req_type == B1Types::B1T_BYTE) ? L"LBU" :
											((init_type == B1Types::B1T_INT && req_type != B1Types::B1T_WORD) || (init_type == B1Types::B1T_WORD && req_type == B1Types::B1T_INT)) ? L"LH" :
											((init_type == B1Types::B1T_WORD && req_type != B1Types::B1T_INT) || (init_type == B1Types::B1T_INT && req_type == B1Types::B1T_WORD)) ? L"LHU" : L"LW";

				add_op(*_curr_code_sec, inst + L" " + res_val + L", " + symbol, is_volatile);
			}
			else
			{
				return C1_T_ERROR::C1_RES_EINTERR;
			}

			if(rvt == LVT::LVT_REG)
			{
				if(req_type == B1Types::B1T_STRING)
				{
					auto err = rv32_cvt_to_string(init_type, res_val, copy_string);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				if(init_type != req_type && init_type != B1Types::B1T_BYTE)
				{
					rv32_cvt_num_types(req_type, res_val);
				}
			}
		}
		else
		{
			// function without arguments
			if(req_valtype & LVT::LVT_REG)
			{
				RV32_USES_REG(L"RA");

				rvt = LVT::LVT_REG;

				add_call_op(fn->iname);

				if(init_type != req_type && init_type != B1Types::B1T_BYTE && init_type != B1Types::B1T_STRING)
				{
					rv32_cvt_num_types(req_type, L"A0");
				}

				if(res_val != L"A0")
				{
					add_op(*_curr_code_sec, L"MV " + res_val + L", A0", false);
				}
			}
			else
			{
				return C1_T_ERROR::C1_RES_EINTERR;
			}
		}
	}

	if(res_valtype != nullptr)
	{
		*res_valtype = rvt;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// allocates array of default size if necessary
C1_T_ERROR C1RV32Compiler::rv32_arr_alloc_def(const B1_CMP_VAR &var)
{
	int32_t dim_size = (10 - b1_opt_base_val) + 1;
	int32_t dimnum, size = 1;

	dimnum = var.dim_num;

	if(dimnum < 1 || dimnum > B1_MAX_VAR_DIM_NUM)
	{
		return static_cast<C1_T_ERROR>(B1_RES_EWSUBSCNT);
	}

	if((_opt_nocheck && b1_opt_explicit_val != 0) || (!var.is_volatile && _allocated_arrays.find(var.name) != _allocated_arrays.end()))
	{
		return C1_T_ERROR::C1_RES_OK;
	}

	// check if memory is allocated
	const auto label = emit_label(true);
	add_op(*_curr_code_sec, L"LW A0, " + var.name, var.is_volatile);
	_req_symbols.insert(var.name);
	add_op(*_curr_code_sec, L"BNE ZERO, A0, " + label, false);
	_req_symbols.insert(label);

	RV32_USES_REG(L"RA");

	if(b1_opt_explicit_val == 0)
	{
		RV32_USES_REG(L"A1");

		for(int i = 0; i < dimnum; i++)
		{
			size *= dim_size;
		}

		int32_t size1 = (var.type == B1Types::B1T_BYTE) ? 1 :
						(var.type == B1Types::B1T_INT || var.type == B1Types::B1T_WORD) ? 2 : 4;

		add_op(*_curr_code_sec, L"LI A1, " + Utils::str_tohex32(size * size1), false);

		add_call_op(L"__LIB_MEM_ALC");

		// save address
		add_op(*_curr_code_sec, L"SW A0, " + var.name, var.is_volatile);

		// save array sizes if necessary
		if(!var.fixed_size)
		{
			add_op(*_curr_code_sec, L"LI A1, " + std::wstring((b1_opt_base_val == 1) ? L"1" : L"0"), false);
			for(int i = 0; i < dimnum; i++)
			{
				add_op(*_curr_code_sec, L"SW A1, " + var.name + L" + " + Utils::str_tohex32(4 + i * 8), var.is_volatile);
			}

			add_op(*_curr_code_sec, L"LI A1, " + Utils::str_tohex32(dim_size), false);
			for(int i = 0; i < dimnum; i++)
			{
				add_op(*_curr_code_sec, L"SW A1, " + var.name + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var.is_volatile);
			}
		}
	}
	else
	{
		add_op(*_curr_code_sec, L"LI A0, " + _RTE_error_names[B1C_T_RTERROR::B1C_RTE_ARR_UNALLOC], false);
		add_op(*_curr_code_sec, L"SB A0, __LIB_ERR_LAST_ERR", false);
		_init_files.push_back(L"__LIB_ERR_LAST_ERR");
		_req_symbols.insert(L"__LIB_ERR_LAST_ERR");
		add_call_op(L"__LIB_ERR_HANDLER");
	}

	add_lbl(*_curr_code_sec, _curr_code_sec->cend(), label, false);
	_all_symbols.insert(label);

	_allocated_arrays.insert(var.name);

	return C1_T_ERROR::C1_RES_OK;
}

// known size and known arguments: no code, offset is returned
// known size and unknown arguments: code, no offset
// if the function sets imm_offset to true, offset variable contains offset from array's base address
// reg register name is used to return offset only if imm_offset = false
C1_T_ERROR C1RV32Compiler::rv32_arr_offset(const B1_CMP_ARG &arg, bool &imm_offset, int32_t &offset, const std::wstring &reg)
{
	auto ma = _mem_areas.find(arg[0].value);
	bool is_ma = ma != _mem_areas.end();
	const auto &var = is_ma ? ma : _vars.find(arg[0].value);
	bool known_size = is_ma ? true : var->second.fixed_size;
	int32_t dims_size;

	bool imm_args = true;
	offset = 0;

	dims_size = 1;

	for(int32_t i = (arg.size() - 2); i >= 0; i--)
	{
		const auto &tv = arg[i + 1];

		if(!B1CUtils::is_imm_val(tv.value))
		{
			imm_args = false;
			break;
		}

		if(known_size)
		{
			int32_t av;

			auto err = Utils::str2int32(tv.value, av);
			if(err != B1_RES_OK)
			{
				return static_cast<C1_T_ERROR>(err);
			}

			// dimension lbound
			av -= var->second.dims[i * 2];

			offset += dims_size * av;
			dims_size *= var->second.dims[i * 2 + 1] - var->second.dims[i * 2] + 1;
		}
	}

	if(known_size && imm_args)
	{
		imm_offset = true;
		return C1_T_ERROR::C1_RES_OK;
	}

	if(imm_offset)
	{
		return C1_T_ERROR::C1_RES_ENOIMMOFF;
	}

	if(arg.size() == 2)
	{
		// one-dimensional array
		auto rv = known_size ? reg : L"T1";
		auto err = rv32_load(arg[1], B1Types::B1T_LONG, LVT::LVT_REG, rv);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}

		if(known_size)
		{
			if(var->second.dims[0] != 0)
			{
				add_op(*_curr_code_sec, L"ADDI " + reg + L", " + reg + L", -" + Utils::str_tohex32(var->second.dims[0]), false);
			}
		}
		else
		{
			if(is_ma || !var->second.is_0_based[0])
			{
				_req_symbols.insert(arg[0].value);
				add_op(*_curr_code_sec, L"LW A0, " + arg[0].value + L" + 4", var->second.is_volatile);
				add_op(*_curr_code_sec, L"SUB " + reg + L", T1, A0", false);
			}
		}
	}
	else
	if(known_size)
	{
		RV32_USES_REG(L"A1");
		RV32_USES_REG(_S1_reg);
		if(!_global_settings.GetMultiplication())
		{
			RV32_USES_REG(L"A2");
			RV32_USES_REG(L"RA");
		}

		// multidimensional array of fixed size
		dims_size = 1;

		for(int32_t i = (arg.size() - 2); i >= 0; i--)
		{
			std::wstring sub_reg = (i == (arg.size() - 2)) ? _S1_reg : L"A1";

			auto err = rv32_load(arg[i + 1], B1Types::B1T_LONG, LVT::LVT_REG, sub_reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			if(var->second.dims[i * 2] != 0)
			{
				add_op(*_curr_code_sec, L"ADDI " + sub_reg + L", " + sub_reg + L", -" + Utils::str_tohex32(var->second.dims[i * 2]), false);
			}

			if(i != (arg.size() - 2))
			{
				if(_global_settings.GetMultiplication())
				{
					add_op(*_curr_code_sec, L"LI A0, " + Utils::str_tohex32(dims_size), false);
					add_op(*_curr_code_sec, L"MUL A0, A1, A0", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LI A2, " + Utils::str_tohex32(dims_size), false);
					add_call_op(L"__LIB_COM_MUL");
				}

				add_op(*_curr_code_sec, L"ADD " + _S1_reg + L", " + _S1_reg + L", A0", false);
			}

			dims_size *= var->second.dims[i * 2 + 1] - var->second.dims[i * 2] + 1;
		}

		if(reg != _S1_reg)
		{
			add_op(*_curr_code_sec, L"MV " + reg + L", " + _S1_reg, false);
		}
	}
	else
	{
		RV32_USES_REG(L"A1");
		RV32_USES_REG(L"A2");
		RV32_USES_REG(_S1_reg);
		if(!_global_settings.GetMultiplication())
		{
			RV32_USES_REG(L"RA");
		}

		// multidimensional array of any size
		_req_symbols.insert(arg[0].value);

		for(int32_t i = (arg.size() - 2); i >= 0; i--)
		{
			std::wstring sub_reg = (i == (arg.size() - 2)) ? _S1_reg : L"A1";

			auto err = rv32_load(arg[i + 1], B1Types::B1T_LONG, LVT::LVT_REG, sub_reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			if(is_ma || !var->second.is_0_based[i])
			{
				// load dimension lbound value
				add_op(*_curr_code_sec, L"LW A0, " + arg[0].value + L" + " + Utils::str_tohex32(4 + i * 8), var->second.is_volatile);
				// calc. zero-based offset
				add_op(*_curr_code_sec, L"SUB " + sub_reg + L", " + sub_reg + L", A0", false);
			}

			if(_global_settings.GetMultiplication())
			{
				if(i == (arg.size() - 2))
				{
					// dimension offset
					add_op(*_curr_code_sec, L"LW A2, " + arg[0].value + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var->second.is_volatile);
				}
				else
				{
					add_op(*_curr_code_sec, L"MUL A0, A1, A2", false);
					add_op(*_curr_code_sec, L"ADD " + _S1_reg + L", " + _S1_reg + L", A0", false);

					if(i != 0)
					{
						add_op(*_curr_code_sec, L"LW A1, " + arg[0].value + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var->second.is_volatile);
						add_op(*_curr_code_sec, L"MUL A2, A1, A2", false);
					}
				}
			}
			else
			{
				if(i == (arg.size() - 2))
				{
					// dimension offset
					add_op(*_curr_code_sec, L"LW A2, " + arg[0].value + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var->second.is_volatile);
				}
				else
				{
					add_call_op(L"__LIB_COM_MUL");
					add_op(*_curr_code_sec, L"ADD " + _S1_reg + L", " + _S1_reg + L", A0", false);

					if(i != 0)
					{
						add_op(*_curr_code_sec, L"LW A1, " + arg[0].value + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var->second.is_volatile);
						add_call_op(L"__LIB_COM_MUL");
						add_op(*_curr_code_sec, L"MV A2, A0", false);
					}
				}
			}
		}

		if(reg != _S1_reg)
		{
			add_op(*_curr_code_sec, L"MV " + reg + L", " + _S1_reg, false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_load_fn_args(const B1_CMP_FN *fn, const B1_CMP_ARG &arg)
{
	// put arguments in registers starting from the last one for them not to
	// be overwritten with __LIB_STR_CPY call in case of string arguments
	for(int arg_ind = fn->args.size(); arg_ind != 0; arg_ind--)
	{
		std::wstring res_val = L"A" + std::to_wstring(arg_ind);

		RV32_USES_REG(res_val);

		auto err = rv32_load(arg[arg_ind], fn->args[arg_ind - 1].type, LVT::LVT_REG, res_val);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_load(const B1_CMP_ARG &arg, const B1Types req_type, LVT req_valtype, std::wstring &res_val, LVT *res_valtype /*= nullptr*/, bool *volatile_var /*= nullptr*/)
{
	if(arg.size() == 1)
	{
		return rv32_load(arg[0], req_type, req_valtype, res_val, res_valtype, volatile_var);
	}

	if(volatile_var != nullptr)
	{
		*volatile_var = false;
	}

	if(!(req_valtype & (LVT::LVT_REG | LVT::LVT_MEMREF)))
	{
		return C1_T_ERROR::C1_RES_EINTERR;
	}

	LVT rvt;
	auto init_type = arg[0].type;

	// subscripted variable or function call
	auto fn = get_fn(arg);

	if(fn == nullptr)
	{
		// subscripted variable
		auto var = _mem_areas.find(arg[0].value);
		bool is_ma = var != _mem_areas.end();
		if(!is_ma)
		{
			var = _vars.find(arg[0].value);
		}
		bool is_volatile = var->second.is_volatile;

		if(var->second.dim_num != arg.size() - 1)
		{
			return static_cast<C1_T_ERROR>(B1_RES_EWRARGCNT);
		}

		if(!is_ma)
		{
			if(!(req_valtype & LVT::LVT_REG))
			{
				return C1_T_ERROR::C1_RES_EINTERR;
			}

			// allocate array of default size if necessary
			auto err = rv32_arr_alloc_def(var->second);
			if(err != static_cast<C1_T_ERROR>(B1_RES_OK))
			{
				return err;
			}

			_req_symbols.insert(var->second.name);
		}

		if(volatile_var != nullptr)
		{
			*volatile_var = is_volatile;
		}

		// calculate memory offset
		// request immediate offset value if LVT_MEMREF is the only option
		bool imm_offset = (req_valtype & LVT::LVT_MEMREF) && !(req_valtype & LVT::LVT_REG);
		int32_t offset = 0;
		std::wstring off_reg = L"T1";
		auto err = rv32_arr_offset(arg, imm_offset, offset, off_reg);
		if(err != static_cast<C1_T_ERROR>(B1_RES_OK))
		{
			return err;
		}

		// memory area or static array
		auto const symbol = is_ma ? (var->second.use_symbol ? var->second.symbol : std::to_wstring(var->second.address)) : (var->second.use_symbol ? var->second.symbol : arg[0].value);

		bool mem_ref_ok = (init_type != B1Types::B1T_STRING) && (req_type != B1Types::B1T_STRING) && (
			init_type == req_type || init_type == B1Types::B1T_LONG || /*(init_type == B1Types::B1T_INT && req_type == B1Types::B1T_WORD) || (init_type == B1Types::B1T_WORD && req_type == B1Types::B1T_INT) ||*/
			((init_type == B1Types::B1T_INT || init_type == B1Types::B1T_WORD) && req_type == B1Types::B1T_BYTE)
			);

		if((req_valtype & LVT::LVT_MEMREF) && mem_ref_ok)
		{
			rvt = LVT::LVT_MEMREF;
			res_val = symbol;
		}
		else
		if(req_valtype & LVT::LVT_REG)
		{
			rvt = LVT::LVT_REG;

			const std::wstring inst =	(init_type == B1Types::B1T_BYTE || req_type == B1Types::B1T_BYTE) ? L"LBU" :
										((init_type == B1Types::B1T_INT && req_type != B1Types::B1T_WORD) || (init_type == B1Types::B1T_WORD && req_type == B1Types::B1T_INT)) ? L"LH" :
										((init_type == B1Types::B1T_WORD && req_type != B1Types::B1T_INT) || (init_type == B1Types::B1T_INT && req_type == B1Types::B1T_WORD)) ? L"LHU" : L"LW";

			int32_t size1 = 1;

			if(init_type == B1Types::B1T_INT || init_type == B1Types::B1T_WORD)
			{
				size1 = 2;
			}
			else
			if(init_type == B1Types::B1T_LONG || init_type == B1Types::B1T_STRING)
			{
				size1 = 4;
			}

			if(imm_offset)
			{
				offset *= size1;
			}
			else
			{
				if(size1 != 1)
				{
					// size1 / 2 is correct for 2-byte and 4-byte types only
					add_op(*_curr_code_sec, L"SLLI " + off_reg + L", " + off_reg + L", " + std::to_wstring(size1 / 2), false);
				}
			}

			if(is_ma)
			{
				if(imm_offset)
				{
					add_op(*_curr_code_sec, inst + L" " + res_val + L", " + symbol + L" + " + Utils::str_tohex32(offset), is_volatile);
				}
				else
				{
					add_op(*_curr_code_sec, inst + L" " + res_val + L", " + symbol + L"(" + off_reg + L")", is_volatile);
				}
			}
			else
			{
				if(imm_offset)
				{
					add_op(*_curr_code_sec, L"LW T2, " + symbol, is_volatile);
					add_op(*_curr_code_sec, inst + L" " + res_val + L", " + Utils::str_tohex32(offset) + L"(T2)", is_volatile);
				}
				else
				{
					add_op(*_curr_code_sec, L"LW T2, " + symbol, is_volatile);
					add_op(*_curr_code_sec, L"ADD T2, T2, " + off_reg, false);
					add_op(*_curr_code_sec, inst + L" " + res_val + L", 0(T2)", is_volatile);
				}
			}
		}
		else
		{
			return C1_T_ERROR::C1_RES_EINTERR;
		}

		if(rvt == LVT::LVT_REG)
		{
			if(req_type == B1Types::B1T_STRING)
			{
				auto err = rv32_cvt_to_string(init_type, res_val, true);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			if(init_type != req_type && init_type != B1Types::B1T_BYTE)
			{
				rv32_cvt_num_types(req_type, res_val);
			}
		}
	}
	else
	{
		rvt = LVT::LVT_REG;

		// function call
		if(!(req_valtype & LVT::LVT_REG))
		{
			return C1_T_ERROR::C1_RES_EINTERR;
		}

		// check for inline functions
		if(fn->args.size() == 1 && fn->isstdfn && fn->iname.empty())
		{
			// check for data type conversion functions
			if((fn->name == L"CBYTE" || fn->name == L"CINT" || fn->name == L"CWRD" || fn->name == L"CLNG") && (req_valtype & LVT::LVT_REG))
			{
				auto err = rv32_load(arg[1], fn->rettype, LVT::LVT_REG, res_val);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				if(req_type == B1Types::B1T_STRING)
				{
					err = rv32_cvt_to_string(fn->rettype, res_val, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				if(fn->rettype != req_type && fn->rettype != B1Types::B1T_BYTE)
				{
					rv32_cvt_num_types(req_type, res_val);
				}

				if(res_valtype != nullptr)
				{
					*res_valtype = LVT::LVT_REG;
				}

				return C1_T_ERROR::C1_RES_OK;
			}

			// check for PEEK inline functions
			if((fn->name == L"PEEK" || fn->name == L"PEEKI" || fn->name == L"PEEKW" || fn->name == L"PEEKL") && (req_valtype & LVT::LVT_REG))
			{
				// get address
				auto err = rv32_load(arg[1], B1Types::B1T_LONG, LVT::LVT_REG, res_val);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				// load value
				if(fn->rettype == B1Types::B1T_BYTE)
				{
					add_op(*_curr_code_sec, L"LBU " + res_val + L", 0(" + res_val + L")", false);
				}
				else
				if(fn->rettype == B1Types::B1T_INT)
				{
					add_op(*_curr_code_sec, L"LH " + res_val + L", 0(" + res_val + L")", false);
				}
				else
				if(fn->rettype == B1Types::B1T_WORD)
				{
					add_op(*_curr_code_sec, L"LHU " + res_val + L", 0(" + res_val + L")", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LW " + res_val + L", 0(" + res_val + L")", false);
				}

				if(req_type == B1Types::B1T_STRING)
				{
					err = rv32_cvt_to_string(fn->rettype, res_val, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				if(fn->rettype != req_type && fn->rettype != B1Types::B1T_BYTE)
				{
					rv32_cvt_num_types(req_type, res_val);
				}

				if(res_valtype != nullptr)
				{
					*res_valtype = LVT::LVT_REG;
				}

				return C1_T_ERROR::C1_RES_OK;
			}

			return C1_T_ERROR::C1_RES_EINTERR;
		}

		if(fn->args.size() == 2 && fn->isstdfn && fn->iname.empty())
		{
			if(fn->name == L"IOCTL" || fn->name == L"IOCTL$")
			{
				auto err = rv32_write_ioctl_fn(arg, res_val);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				if(req_type == B1Types::B1T_STRING)
				{
					err = rv32_cvt_to_string(init_type, res_val, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				{
					if(init_type != req_type && init_type != B1Types::B1T_BYTE && init_type != B1Types::B1T_STRING)
					{
						rv32_cvt_num_types(req_type, res_val);
					}
				}

				if(res_valtype != nullptr)
				{
					*res_valtype = LVT::LVT_REG;
				}

				return C1_T_ERROR::C1_RES_OK;
			}
		}

		auto err = rv32_load_fn_args(fn, arg);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}

		RV32_USES_REG(L"RA");
		add_call_op(fn->iname);

		if(res_val != L"A0")
		{
			add_op(*_curr_code_sec, L"MV " + res_val + L", A0", false);
		}

		if(req_type == B1Types::B1T_STRING)
		{
			err = rv32_cvt_to_string(init_type, res_val, false);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}
		else
		{
			if(init_type != req_type && init_type != B1Types::B1T_BYTE && init_type != B1Types::B1T_STRING)
			{
				rv32_cvt_num_types(req_type, res_val);
			}
		}
	}

	if(res_valtype != nullptr)
	{
		*res_valtype = rvt;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// calculates array size (in bytes), saves array dimensions in its header and returns the calculated size in a register
C1_T_ERROR C1RV32Compiler::rv32_init_array(const B1_CMP_CMD &cmd, const B1_CMP_VAR &var, std::wstring &res_reg, bool use_S1_reg)
{
	int32_t size1;

	if(!B1CUtils::get_asm_type(cmd.args[1][0].type, nullptr, &size1))
	{
		return C1_T_ERROR::C1_RES_EINVTYPNAME;
	}

	if(var.fixed_size)
	{
		// for fixed size arrays we can use rv32_get_array_size function
		auto err = rv32_get_array_size(var, size1, res_reg, use_S1_reg);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}
	else
	{
		_req_symbols.insert(var.name);

		int32_t dims = (cmd.args.size() - 2) / 2;

		if(dims == 1)
		{
			std::wstring a0 = L"A0";

			// lbound
			auto err = rv32_load(cmd.args[2], B1Types::B1T_LONG, LVT::LVT_REG, a0);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
			// save lbound
			if(use_S1_reg)
			{
				add_op(*_curr_code_sec, L"SW A0, 4(" + _S1_reg + L")", var.is_volatile);
			}
			else
			{
				add_op(*_curr_code_sec, L"SW A0, " + cmd.args[0][0].value + L" + 4", var.is_volatile);
			}

			// ubound
			err = rv32_load(cmd.args[3], B1Types::B1T_LONG, LVT::LVT_REG, res_reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
			// subtract lbound value
			if(use_S1_reg)
			{
				add_op(*_curr_code_sec, L"LW A0, 4(" + _S1_reg + L")", var.is_volatile);
			}
			else
			{
				add_op(*_curr_code_sec, L"LW A0, " + cmd.args[0][0].value + L" + 4", var.is_volatile);
			}
			add_op(*_curr_code_sec, L"SUB " + res_reg + L", " + res_reg + L", A0", false);
			add_op(*_curr_code_sec, L"ADDI " + res_reg + L", " + res_reg + L", 1", false);
			// save dimension size
			if(use_S1_reg)
			{
				add_op(*_curr_code_sec, L"SW " + res_reg + L", 8(" + _S1_reg + L")", var.is_volatile);
			}
			else
			{
				add_op(*_curr_code_sec, L"SW " + res_reg + L", " + cmd.args[0][0].value + L" + 8", var.is_volatile);
			}
		}
		else
		{
			RV32_USES_REG(L"A1");
			RV32_USES_REG(_S0_reg);
			if(!_global_settings.GetMultiplication())
			{
				RV32_USES_REG(L"A2");
				RV32_USES_REG(L"RA");
			}

			for(int32_t i = 0; i < dims; i++)
			{
				// lbound
				std::wstring lb_reg = L"A1";
				auto err = rv32_load(cmd.args[2 + i * 2], B1Types::B1T_LONG, LVT::LVT_REG, lb_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
				// save lbound
				if(use_S1_reg)
				{
					add_op(*_curr_code_sec, L"SW A1, " + Utils::str_tohex32(4 + i * 8) + L"(" + _S1_reg + L")", var.is_volatile);
				}
				else
				{
					add_op(*_curr_code_sec, L"SW A1, " + cmd.args[0][0].value + L" + " + Utils::str_tohex32(4 + i * 8), var.is_volatile);
				}

				// ubound
				std::wstring ub_reg = _global_settings.GetMultiplication() ? L"A0" : L"A2";
				err = rv32_load(cmd.args[2 + i * 2 + 1], B1Types::B1T_LONG, LVT::LVT_REG, ub_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
				// reload lbound value if necessary
				if(cmd.args[2 + i * 2 + 1].size() != 1)
				{
					if(use_S1_reg)
					{
						add_op(*_curr_code_sec, L"LW A1, " + Utils::str_tohex32(4 + i * 8) + L"(" + _S1_reg + L")", var.is_volatile);
					}
					else
					{
						add_op(*_curr_code_sec, L"LW A1, " + cmd.args[0][0].value + L" + " + Utils::str_tohex32(4 + i * 8), var.is_volatile);
					}
				}
				// subtract lbound value
				if(_global_settings.GetMultiplication())
				{
					add_op(*_curr_code_sec, L"SUB A1, A0, A1", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"SUB A1, A2, A1", false);
				}
				add_op(*_curr_code_sec, L"ADDI A1, A1, 1", false);
				// save dimension size
				if(use_S1_reg)
				{
					add_op(*_curr_code_sec, L"SW A1, " + Utils::str_tohex32(4 + i * 8 + 4) + L"(" + _S1_reg + L")", var.is_volatile);
				}
				else
				{
					add_op(*_curr_code_sec, L"SW A1, " + cmd.args[0][0].value + L" + " + Utils::str_tohex32(4 + i * 8 + 4), var.is_volatile);
				}

				if(i != 0)
				{
					if(_global_settings.GetMultiplication())
					{
						add_op(*_curr_code_sec, L"MUL " + _S0_reg + L", A1, " + _S0_reg, false);
					}
					else
					{
						add_op(*_curr_code_sec, L"MV A2, " + _S0_reg, false);
						add_call_op(L"__LIB_COM_MUL", var.is_volatile);
						add_op(*_curr_code_sec, L"MV " + _S0_reg + L", A0", false);
					}
				}
				else
				{
					add_op(*_curr_code_sec, L"MV " + _S0_reg  + L", A1", false);
				}
			}

			if(res_reg != _S0_reg)
			{
				add_op(*_curr_code_sec, L"MV " + res_reg + L", " + _S0_reg, false);
			}
		}

		if(size1 != 1)
		{
			// size1 / 2 is correct for 2-byte and 4-byte types only
			add_op(*_curr_code_sec, L"SLLI " + res_reg + L", " + res_reg + L", " + std::to_wstring(size1 / 2), false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_st_ga(const B1_CMP_CMD &cmd, const B1_CMP_VAR &var)
{
	// rv32_init_array function can use S1 register for the array base address if alll array size arguments are scalar
	bool use_S1_reg = true;

	for(auto a = cmd.args.cbegin() + 2; a != cmd.args.cend(); a++)
	{
		if(a->size() != 1)
		{
			use_S1_reg = false;
			break;
		}
	}
	
	RV32_USES_REG(L"A1");
	if(use_S1_reg)
	{
		RV32_USES_REG(_S1_reg);
	}
	RV32_USES_REG(L"RA");

	// report error if the array is already allocated
	_req_symbols.insert(var.name);

	if(use_S1_reg)
	{
		add_op(*_curr_code_sec, L"LA " + _S1_reg + L", " + cmd.args[0][0].value, false);
		add_op(*_curr_code_sec, L"LW A1, 0(" + _S1_reg + L")", var.is_volatile);
	}
	else
	{
		add_op(*_curr_code_sec, L"LW A1, " + cmd.args[0][0].value, var.is_volatile);
	}
	const auto label = emit_label(true);
	add_op(*_curr_code_sec, L"BEQ ZERO, A1, " + label, false);
	_req_symbols.insert(label);
	add_op(*_curr_code_sec, L"LI A1, " + _RTE_error_names[B1C_T_RTERROR::B1C_RTE_ARR_ALLOC], false);
	add_op(*_curr_code_sec, L"SB A1, __LIB_ERR_LAST_ERR", false);
	_init_files.push_back(L"__LIB_ERR_LAST_ERR");
	_req_symbols.insert(L"__LIB_ERR_LAST_ERR");
	add_call_op(L"__LIB_ERR_HANDLER");
	add_lbl(*_curr_code_sec, _curr_code_sec->cend(), label, false);
	_all_symbols.insert(label);

	std::wstring reg = L"A1";
	auto err = rv32_init_array(cmd, var, reg, use_S1_reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	add_call_op(L"__LIB_MEM_ALC");

	// save address
	if(use_S1_reg)
	{
		add_op(*_curr_code_sec, L"SW A0, 0(" + _S1_reg + L")", var.is_volatile);
	}
	else
	{
		add_op(*_curr_code_sec, L"SW A0, " + cmd.args[0][0].value, var.is_volatile);
	}

	return C1_T_ERROR::C1_RES_OK;
}

// stores register value in the scalar variable. Ax, Sx or Tx register (except T0) can be used with this function
C1_T_ERROR C1RV32Compiler::rv32_store(const B1_TYPED_VALUE &tv, const std::wstring &reg)
{
	if(Utils::check_const_name(tv.value))
	{
		return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
	}

	const std::wstring inst =	(tv.type == B1Types::B1T_BYTE) ? L"SB" :
								(tv.type == B1Types::B1T_INT || tv.type == B1Types::B1T_WORD) ? L"SH" : L"SW";

	if(_locals.find(tv.value) != _locals.end())
	{
		// local variable
		int32_t offset = _stack_offset.find(tv.value)->second * 4;

		// for SW/LW instructions upper offset limit is 2047
		if(offset < 0 || offset > 2044)
		{
			return C1_T_ERROR::C1_RES_ESTCKOVF;
		}

		if(tv.type == B1Types::B1T_STRING)
		{
			if(_clear_locals.find(tv.value) == _clear_locals.cend())
			{
				RV32_USES_REG(L"A1");
				RV32_USES_REG(L"RA");

				if(reg == L"A1")
				{
					add_op(*_curr_code_sec, L"LW A0, " + Utils::str_tohex32(offset) + L"(SP)", false);
					add_op(*_curr_code_sec, L"SW A1, " + Utils::str_tohex32(offset) + L"(SP)", false);
					add_op(*_curr_code_sec, L"MV A1, A0", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LW A1, " + Utils::str_tohex32(offset) + L"(SP)", false);
					add_op(*_curr_code_sec, L"SW " + reg + L", " + Utils::str_tohex32(offset) + L"(SP)", false);
				}
				add_call_op(L"__LIB_STR_RLS");
			}
			else
			{
				_clear_locals.erase(tv.value);
				add_op(*_curr_code_sec, L"SW " + reg + L", " + Utils::str_tohex32(offset) + L"(SP)", false);
			}
		}
		else
		{
			add_op(*_curr_code_sec, inst + L" " + reg + L", " + Utils::str_tohex32(offset) + L"(SP)", false);
		}
	}
	else
	{
		// simple variable
		auto var = _mem_areas.find(tv.value);
		bool is_ma = var != _mem_areas.end();
		if(!is_ma)
		{
			var = _vars.find(tv.value);
		}
		bool is_volatile = var->second.is_volatile;

		std::wstring dst = is_ma ? (var->second.use_symbol ? var->second.symbol : std::to_wstring(var->second.address)) : (var->second.use_symbol ? var->second.symbol : tv.value);

		if(!is_ma)
		{
			_req_symbols.insert(var->second.name);
		}

		if(tv.type == B1Types::B1T_STRING)
		{
			RV32_USES_REG(L"A1");
			RV32_USES_REG(L"RA");

			if(reg == L"A1")
			{
				add_op(*_curr_code_sec, L"LW A0, " + dst, is_volatile);
				add_op(*_curr_code_sec, L"SW A1, " + dst, is_volatile);
				add_op(*_curr_code_sec, L"MV A1, A0", false);
			}
			else
			{
				add_op(*_curr_code_sec, L"LW A1, " + dst, is_volatile);
				add_op(*_curr_code_sec, L"SW " + reg + L", " + dst, is_volatile);
			}
			add_call_op(L"__LIB_STR_RLS");
		}
		else
		{
			add_op(*_curr_code_sec, inst + L" " + reg + L", " + dst, is_volatile);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

// stores register value in the variable specified with arg. in case of subscripted variable the register must be S0
// (other Sx register are acceptable too, except S1)
C1_T_ERROR C1RV32Compiler::rv32_store(const B1_CMP_ARG &arg, const std::wstring &reg)
{
	if(arg.size() == 1)
	{
		return rv32_store(arg[0], reg);
	}

	// subscripted variable
	auto var = _mem_areas.find(arg[0].value);
	// memory area or static array
	bool is_ma = var != _mem_areas.end();
	if(!is_ma)
	{
		var = _vars.find(arg[0].value);
	}
	bool is_volatile = var->second.is_volatile;

	std::wstring dst = is_ma ? (var->second.use_symbol ? var->second.symbol : std::to_wstring(var->second.address)) : (var->second.use_symbol ? var->second.symbol : arg[0].value);

	if(var->second.dim_num != arg.size() - 1)
	{
		return static_cast<C1_T_ERROR>(B1_RES_EWRARGCNT);
	}

	if(!is_ma)
	{
		_req_symbols.insert(var->second.name);

		// allocate array of default size if necessary
		auto err = rv32_arr_alloc_def(var->second);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	// calculate memory offset
	bool imm_offset = true;
	int32_t offset = 0;
	auto err = rv32_arr_offset(arg, imm_offset, offset, L"");
	if(err != C1_T_ERROR::C1_RES_OK && err != C1_T_ERROR::C1_RES_ENOIMMOFF)
	{
		return err;
	}

	std::wstring off_reg = (arg[0].type == B1Types::B1T_STRING) ? L"A0" : L"T1";

	if(err == C1_T_ERROR::C1_RES_ENOIMMOFF)
	{
		// rv32_arr_offset function uses S1 register in case of two or more dimensional array,
		// so we can reuse it as offset register (off_reg)
		if(arg.size() > 2)
		{
			RV32_USES_REG(_S1_reg);
			off_reg = _S1_reg;
		}
		imm_offset = false;
		offset = 0;
		err = rv32_arr_offset(arg, imm_offset, offset, off_reg);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	// store value
	if(arg[0].type == B1Types::B1T_STRING)
	{
		RV32_USES_REG(L"A1");
		RV32_USES_REG(L"RA");

		if(imm_offset)
		{
			offset *= 4;
		}
		else
		{
			add_op(*_curr_code_sec, L"SLLI " + off_reg + L", " + off_reg + L", 2", false);
		}

		if(is_ma)
		{
			if(imm_offset)
			{
				// get previous string
				add_op(*_curr_code_sec, L"LW A1, " + dst + L" + " + Utils::str_tohex32(offset), is_volatile);
				// write new string
				add_op(*_curr_code_sec, L"SW " + reg + L", " + dst + L" + " + Utils::str_tohex32(offset), is_volatile);
				add_call_op(L"__LIB_STR_RLS");
			}
			else
			{
				// offset is in A0 or S1 register
				// get previous string
				add_op(*_curr_code_sec, L"LW A1, " + dst + L"(" + off_reg + L")", is_volatile);
				// write new string
				add_op(*_curr_code_sec, L"SW " + reg + L", " + dst + L"(" + off_reg + L")", is_volatile);
				// release previous string
				add_call_op(L"__LIB_STR_RLS");
			}
		}
		else
		{
			if(imm_offset)
			{
				add_op(*_curr_code_sec, L"LW A0, " + dst, is_volatile);
				// get previous string
				add_op(*_curr_code_sec, L"LW A1, " + Utils::str_tohex32(offset) + L"(A0)", is_volatile);
				// write new string
				add_op(*_curr_code_sec, L"SW " + reg + L", " + Utils::str_tohex32(offset) + L"(A0)", is_volatile);
				// release previous string
				add_call_op(L"__LIB_STR_RLS");
			}
			else
			{
				// offset is in A0 or S1 register
				add_op(*_curr_code_sec, L"LW A1, " + dst, is_volatile);
				add_op(*_curr_code_sec, L"ADD " + off_reg + L", " + off_reg + L", A1", false);
				// get previous string
				add_op(*_curr_code_sec, L"LW A1, 0(" + off_reg + L")", is_volatile);
				// write new string
				add_op(*_curr_code_sec, L"SW " + reg + L", 0(" + off_reg + L")", is_volatile);
				// release previous string
				add_call_op(L"__LIB_STR_RLS");
			}
		}
	}
	else
	{
		if(arg[0].type == B1Types::B1T_INT || arg[0].type == B1Types::B1T_WORD)
		{
			if(imm_offset)
			{
				offset *= 2;
			}
			else
			{
				add_op(*_curr_code_sec, L"SLLI " + off_reg + L", " + off_reg + L", 1", false);
			}
		}
		else
		if(arg[0].type == B1Types::B1T_LONG)
		{
			if(imm_offset)
			{
				offset *= 4;
			}
			else
			{
				add_op(*_curr_code_sec, L"SLLI " + off_reg + L", " + off_reg + L", 2", false);
			}
		}

		const std::wstring inst =	(arg[0].type == B1Types::B1T_BYTE) ? L"SB" :
									(arg[0].type == B1Types::B1T_INT || arg[0].type == B1Types::B1T_WORD) ? L"SH" : L"SW";

		if(is_ma)
		{
			if(imm_offset)
			{
				add_op(*_curr_code_sec, inst + L" " + reg + L", " + dst + L" + " + Utils::str_tohex32(offset), is_volatile);
			}
			else
			{
				add_op(*_curr_code_sec, inst + L" " + reg + L", " + dst + L"(" + off_reg + L")", is_volatile);
			}
		}
		else
		{
			if(imm_offset)
			{
				add_op(*_curr_code_sec, L"LW A0, " + dst, is_volatile);
				add_op(*_curr_code_sec, inst + L" " + reg + L", " + Utils::str_tohex32(offset) + L"(A0)", is_volatile);
			}
			else
			{
				// offset is in T1 or S1 register
				add_op(*_curr_code_sec, L"LW A0, " + dst, is_volatile);
				add_op(*_curr_code_sec, L"ADD A0, A0, " + off_reg, false);
				add_op(*_curr_code_sec, inst + L" " + reg + L", 0(A0)", is_volatile);
			}
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_assign(const B1_CMP_CMD &cmd, bool omit_zero_init)
{
	if(cmd.cmd != L"=")
	{
		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	bool can_omit_init;
	bool is_volatile;

	auto var = _mem_areas.find(cmd.args[1][0].value);
	if(var == _mem_areas.cend())
	{
		var = _vars.find(cmd.args[1][0].value);
		is_volatile = (var != _vars.cend()) && var->second.is_volatile;
		// allow omitting initialization of non-volatile variables
		can_omit_init = (var != _vars.cend()) && (!is_volatile);
	}
	else
	{
		is_volatile = var->second.is_volatile;
		// allow omitting initialization of non-volatile static variables only
		can_omit_init = var->second.use_symbol && (!is_volatile);
	}

	std::wstring srcval; //                                                                                       any err. code is ok here
	auto err = /*(cmd.args[1].size() == 1) ?*/ rv32_load(cmd.args[0], cmd.args[1][0].type, LVT::LVT_IMMVAL, srcval);// : C1_T_ERROR::C1_RES_EINTERR;
	bool zero_val = (err == C1_T_ERROR::C1_RES_OK && (srcval == L"0" || srcval == L"0x0" || srcval == L"0X0" || (cmd.args[0][0].type == B1Types::B1T_STRING && cmd.args[0][0].value == L"\"\"")));

	// omit initialization of scalar non-volatile variables in .CODE INIT section
	if(omit_zero_init && cmd.args[1].size() == 1 && (cmd.args[1][0].type == B1Types::B1T_BYTE || cmd.args[1][0].type == B1Types::B1T_INT || cmd.args[1][0].type == B1Types::B1T_WORD || cmd.args[1][0].type == B1Types::B1T_LONG))
	{
		if(can_omit_init)
		{
			if(zero_val)
			{
				return C1_T_ERROR::C1_RES_OK;
			}
		}
	}

	std::wstring reg = L"A0";

	if(zero_val && !(cmd.args[1][0].type != cmd.args[0][0].type && (cmd.args[0][0].type == B1Types::B1T_STRING || cmd.args[1][0].type == B1Types::B1T_STRING)))
	{
		reg = L"ZERO";
	}
	else
	{
		LVT req_valtype = LVT::LVT_REG | LVT::LVT_REGARG;

		if(cmd.args[1].size() != 1)
		{
			RV32_USES_REG(_S0_reg);

			reg = _S0_reg;
			req_valtype = LVT::LVT_REG;
		}

		err = rv32_load(cmd.args[0], cmd.args[1][0].type, req_valtype, reg);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	err = rv32_store(cmd.args[1], reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_un_op(const B1_CMP_CMD &cmd, bool omit_zero_init)
{
	if(cmd.cmd == L"=")
	{
		return rv32_assign(cmd, omit_zero_init);
	}

	std::wstring reg = L"A0";

	if(cmd.args[1].size() != 1)
	{
		RV32_USES_REG(_S0_reg);

		reg = _S0_reg;
	}

	std::wstring res_reg = reg;

	auto err = rv32_load(cmd.args[0], cmd.args[0][0].type, LVT::LVT_REG | LVT::LVT_REGARG, reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(cmd.cmd == L"-")
	{
		add_op(*_curr_code_sec, L"NEG " + res_reg + L", " + reg, false);
	}
	else
	// bitwise NOT
	if(cmd.cmd == L"!")
	{
		add_op(*_curr_code_sec, L"NOT " + res_reg + L", " + reg, false);
	}

	if(cmd.args[1][0].type == B1Types::B1T_STRING)
	{
		rv32_cvt_num_types(cmd.args[0][0].type, res_reg);

		auto err = rv32_cvt_to_string(cmd.args[0][0].type, res_reg, false);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}
	else
	if(cmd.args[0][0].type != cmd.args[1][0].type &&
		(
			(cmd.args[0][0].type == B1Types::B1T_BYTE) ||
			((cmd.args[0][0].type == B1Types::B1T_INT || cmd.args[0][0].type == B1Types::B1T_WORD) && cmd.args[1][0].type == B1Types::B1T_LONG)
		)
	)
	{
		rv32_cvt_num_types(cmd.args[0][0].type, res_reg);
	}

	err = rv32_store(cmd.args[1], res_reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// additive operations
C1_T_ERROR C1RV32Compiler::rv32_add_op(const B1_CMP_CMD &cmd)
{
	B1Types com_type = B1Types::B1T_UNKNOWN;
	std::wstring val1, val2, res_reg;
	bool comp = false;

	B1_CMP_ARG arg1 = cmd.args[0];
	B1_CMP_ARG arg2 = cmd.args[1];

	auto err = B1CUtils::get_com_type(arg1[0].type, arg2[0].type, com_type, comp);
	if(err != B1_RES_OK)
	{
		return static_cast<C1_T_ERROR>(err);
	}

	if(cmd.cmd != L"+")
	{
		if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
		{
			return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
		}
	}

	if(com_type == B1Types::B1T_STRING)
	{
		RV32_USES_REG(_S0_reg);
		RV32_USES_REG(L"A1");
		RV32_USES_REG(L"A2");
		RV32_USES_REG(L"RA");

		val2 = _S0_reg;
		auto err1 = rv32_load(arg2, com_type, LVT::LVT_REG, val2);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
		
		val1 = L"A1";
		err1 = rv32_load(arg1, com_type, LVT::LVT_REG, val1);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}

		add_op(*_curr_code_sec, L"MV A2, " + _S0_reg, false);

		add_call_op(L"__LIB_STR_APD");

		add_op(*_curr_code_sec, L"MV " + _S0_reg + L", A0", false);

		res_reg = _S0_reg;
	}
	else
	{
		LVT vt1 = LVT::LVT_NONE, vt2 = LVT::LVT_NONE;

		res_reg = L"A0";
		if(cmd.args[2][0].type == B1Types::B1T_STRING || cmd.args[2].size() != 1)
		{
			RV32_USES_REG(_S0_reg);
			res_reg = _S0_reg;
		}

		C1_T_ERROR err1 = rv32_load(arg1, com_type, LVT::LVT_IMMVAL, val1, &vt1);
		C1_T_ERROR err2 = rv32_load(arg2, com_type, LVT::LVT_IMMVAL, val2, &vt2);

		// one or both args are imm. values
		if(err1 == C1_T_ERROR::C1_RES_OK && err2 == C1_T_ERROR::C1_RES_OK)
		{
			add_op(*_curr_code_sec, L"LI " + res_reg + L", " + val1 + L" " + cmd.cmd + L" " + val2, false);
		}
		else
		if(err1 == C1_T_ERROR::C1_RES_OK)
		{
			val2 = res_reg;

			err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}
			if(cmd.cmd == L"+")
			{
				add_op(*_curr_code_sec, L"ADDI " + res_reg + L", " + val2 + L", " + val1, false);
			}
			else
			{
				// <imm_val> - <fn_arg>/A0
				add_op(*_curr_code_sec, L"LI " + res_reg + L", " + val1, false);
				add_op(*_curr_code_sec, L"SUB " + res_reg + L", " + res_reg + L", " + val2, false);
			}
		}
		else
		if(err2 == C1_T_ERROR::C1_RES_OK)
		{
			val1 = res_reg;

			err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
			if(cmd.cmd == L"+")
			{
				add_op(*_curr_code_sec, L"ADDI " + res_reg + L", " + val1 + L", " + val2, false);
			}
			else
			{
				// <fn_arg>/A0 - <imm_val>
				add_op(*_curr_code_sec, L"ADDI " + res_reg + L", " + val1 + L", -" + val2, false);
			}
		}
		else
		{
			if(B1CUtils::is_fn_arg(arg1[0].value))
			{
				val2 = res_reg;

				err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val2, &vt2);
				if(err2 != C1_T_ERROR::C1_RES_OK)
				{
					return err2;
				}
				err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG, val1, &vt1);
				if(err1 != C1_T_ERROR::C1_RES_OK)
				{
					return err1;
				}

				if(cmd.cmd == L"+")
				{
					add_op(*_curr_code_sec, L"ADD " + res_reg + L", " + val1 + L", " + val2, false);
				}
				else
				{
					add_op(*_curr_code_sec, L"SUB " + res_reg + L", " + val1 + L", " + val2, false);
				}
			}
			else
			if(B1CUtils::is_fn_arg(arg2[0].value))
			{
				val1 = res_reg;

				err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
				if(err1 != C1_T_ERROR::C1_RES_OK)
				{
					return err1;
				}
				err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG, val2, &vt2);
				if(err2 != C1_T_ERROR::C1_RES_OK)
				{
					return err2;
				}

				if(cmd.cmd == L"+")
				{
					add_op(*_curr_code_sec, L"ADD " + res_reg + L", " + val1 + L", " + val2, false);
				}
				else
				{
					add_op(*_curr_code_sec, L"SUB " + res_reg + L", " + val1 + L", " + val2, false);
				}
			}
			else
			{
				RV32_USES_REG(_S0_reg);
				val2 = _S0_reg;
				val1 = L"A0";

				err2 = rv32_load(arg2, com_type, LVT::LVT_REG, val2, &vt2);
				if(err2 != C1_T_ERROR::C1_RES_OK)
				{
					return err2;
				}
				err1 = rv32_load(arg1, com_type, LVT::LVT_REG, val1, &vt1);
				if(err1 != C1_T_ERROR::C1_RES_OK)
				{
					return err1;
				}

				if(cmd.cmd == L"+")
				{
					add_op(*_curr_code_sec, L"ADD " + res_reg + L", " + val1 + L", " + val2, false);
				}
				else
				{
					add_op(*_curr_code_sec, L"SUB " + res_reg + L", " + val1 + L", " + val2, false);
				}
			}
		}

		if(cmd.args[2][0].type == B1Types::B1T_STRING)
		{
			rv32_cvt_num_types(com_type, res_reg);

			err1 = rv32_cvt_to_string(com_type, res_reg, false);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
		}
		else
		if(com_type != cmd.args[2][0].type &&
			(
				(com_type == B1Types::B1T_BYTE) ||
				((com_type == B1Types::B1T_INT || com_type == B1Types::B1T_WORD) && cmd.args[2][0].type == B1Types::B1T_LONG)
			)
		)
		{
			rv32_cvt_num_types(com_type, res_reg);
		}
	}

	auto err1 = rv32_store(cmd.args[2], res_reg);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// multiplicative operations using native RISC-V instructions MUL, DIV, REM (*, /, MOD)
C1_T_ERROR C1RV32Compiler::rv32_mul_op_M_ext(const B1_CMP_CMD &cmd)
{
	if ((cmd.cmd == L"*" && !_global_settings.GetMultiplication()) ||
		((cmd.cmd == L"/" || cmd.cmd == L"%") && !_global_settings.GetDivision()) ||
		(cmd.cmd == L"^")
		)
	{
		return C1_T_ERROR::C1_RES_EINTERR;
	}

	B1Types com_type;
	bool comp = false;

	B1_CMP_ARG arg1 = cmd.args[0];
	B1_CMP_ARG arg2 = cmd.args[1];

	if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	auto err = B1CUtils::get_com_type(arg1[0].type, arg2[0].type, com_type, comp);
	if(err != B1_RES_OK)
	{
		return static_cast<C1_T_ERROR>(err);
	}

	auto inst =	(cmd.cmd == L"*") ? L"MUL" :
				(cmd.cmd == L"/") ? L"DIV" :
				(cmd.cmd == L"%") ? L"REM" : std::wstring();
	if(inst.empty())
	{
		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	std::wstring res_reg = L"A0";
	if(cmd.args[2].size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		res_reg = _S0_reg;
	}
	else
	if(cmd.args[2][0].type == B1Types::B1T_STRING)
	{
		RV32_USES_REG(L"A1");
		res_reg = L"A1";
	}

	bool args_swapped = false;
	std::wstring reg1 = L"A0";
	auto a1type = com_type;
	std::wstring reg2 = L"T1";
	auto a2type = com_type;

	if(arg2.size() != 1 && arg1.size() == 1)
	{
		std::swap(arg1, arg2);
		std::swap(reg1, reg2);
		std::swap(a1type, a2type);
		args_swapped = true;
	}

	if(arg2.size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		reg1 = _S0_reg;
	}

	auto err1 = rv32_load(arg1, a1type, (arg1.size() == 1 && arg2.size() == 1) ? (LVT::LVT_REG | LVT::LVT_REGARG) : LVT::LVT_REG, reg1);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	err1 = rv32_load(arg2, a2type, LVT::LVT_REG | LVT::LVT_REGARG, reg2);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	if(args_swapped)
	{
		add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + reg2 + L", " + reg1, false);
	}
	else
	{
		add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + reg1 + L", " + reg2, false);
	}

	if(cmd.args[2][0].type == B1Types::B1T_STRING)
	{
		rv32_cvt_num_types(com_type, res_reg);

		err1 = rv32_cvt_to_string(com_type, res_reg, false);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
	}
	else
	if(com_type != cmd.args[2][0].type &&
		(
			(com_type == B1Types::B1T_BYTE) ||
			((com_type == B1Types::B1T_INT || com_type == B1Types::B1T_WORD) && cmd.args[2][0].type == B1Types::B1T_LONG)
		)
	)
	{
		rv32_cvt_num_types(com_type, res_reg);
	}

	err1 = rv32_store(cmd.args[2], res_reg);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// multiplicative operations (*, /, ^, MOD)
C1_T_ERROR C1RV32Compiler::rv32_mul_op(const B1_CMP_CMD &cmd)
{
	if(
		(cmd.cmd == L"*" && _global_settings.GetMultiplication()) ||
		((cmd.cmd == L"/" || cmd.cmd == L"%") && _global_settings.GetDivision())
		)
	{
		return rv32_mul_op_M_ext(cmd);
	}

	B1Types com_type;
	bool comp = false;

	B1_CMP_ARG arg1 = cmd.args[0];
	B1_CMP_ARG arg2 = cmd.args[1];

	if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	if(cmd.cmd == L"^")
	{
		com_type = arg1[0].type;
	}
	else
	{
		auto err = B1CUtils::get_com_type(arg1[0].type, arg2[0].type, com_type, comp);
		if(err != B1_RES_OK)
		{
			return static_cast<C1_T_ERROR>(err);
		}
	}

	auto fn_name =	(cmd.cmd == L"*") ? L"__LIB_COM_MUL" :
					(cmd.cmd == L"/") ? L"__LIB_COM_DIV" :
					(cmd.cmd == L"%") ? L"__LIB_COM_DIV" :
					(cmd.cmd == L"^") ? L"__LIB_COM_POW" : std::wstring();
	if(fn_name.empty())
	{
		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	std::wstring res_reg = L"A0";
	if(cmd.args[2][0].type == B1Types::B1T_STRING || cmd.args[2].size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		res_reg = _S0_reg;
	}

	std::wstring reg1 = L"A1";
	auto a1type = com_type;
	std::wstring reg2 = L"A2";
	auto a2type = (cmd.cmd == L"^") ? B1Types::B1T_LONG : com_type;

	if(arg2.size() != 1 && arg1.size() == 1)
	{
		std::swap(arg1, arg2);
		std::swap(reg1, reg2);
		std::swap(a1type, a2type);
	}

	std::wstring reg1_real;

	if(arg2.size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		reg1_real = reg1;
		reg1 = _S0_reg;
	}
	RV32_USES_REG(L"A1");
	RV32_USES_REG(L"A2");
	if(cmd.cmd == L"/" || cmd.cmd == L"%")
	{
		RV32_USES_REG(L"A3");
	}
	RV32_USES_REG(L"RA");

	auto err = rv32_load(arg1, a1type, LVT::LVT_REG, reg1);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	err = rv32_load(arg2, a2type, LVT::LVT_REG, reg2);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(arg2.size() != 1)
	{
		add_op(*_curr_code_sec, L"MV " + reg1_real + L", " + reg1, false);
	}

	if(cmd.cmd == L"/" || cmd.cmd == L"%")
	{
		add_op(*_curr_code_sec, L"LI A3, " + std::wstring((cmd.cmd == L"/") ? L"0" : L"1"), false);
	}

	add_call_op(fn_name);

	if(cmd.args[2][0].type == B1Types::B1T_STRING)
	{
		rv32_cvt_num_types(com_type, L"A0");

		err = rv32_cvt_to_string(com_type, L"A0", false);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}
	else
	if(com_type != cmd.args[2][0].type &&
		(
			(com_type == B1Types::B1T_BYTE) ||
			((com_type == B1Types::B1T_INT || com_type == B1Types::B1T_WORD) && cmd.args[2][0].type == B1Types::B1T_LONG)
		)
	)
	{
		rv32_cvt_num_types(com_type, L"A0");
	}

	if(res_reg != L"A0")
	{
		add_op(*_curr_code_sec, L"MV " + res_reg + L", A0", false);
	}

	err = rv32_store(cmd.args[2], res_reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// bitwise AND, OR and XOR operations
C1_T_ERROR C1RV32Compiler::rv32_bit_op(const B1_CMP_CMD &cmd)
{
	B1Types com_type = B1Types::B1T_UNKNOWN;
	std::wstring val1, val2, res_reg;
	bool comp = false;

	B1_CMP_ARG arg1 = cmd.args[0];
	B1_CMP_ARG arg2 = cmd.args[1];

	if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	std::wstring inst, asm_imm_op;
	if(cmd.cmd == L"&")
	{
		inst = L"AND";
		asm_imm_op = L"&";
	}
	else
	if(cmd.cmd == L"|")
	{
		inst = L"OR";
		asm_imm_op = L"|";
	}
	else
	if(cmd.cmd == L"~")
	{
		inst = L"XOR";
		asm_imm_op = L"^";
	}
	else
	{
		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	auto err = B1CUtils::get_com_type(arg1[0].type, arg2[0].type, com_type, comp);
	if(err != B1_RES_OK)
	{
		return static_cast<C1_T_ERROR>(err);
	}

	LVT vt1 = LVT::LVT_NONE, vt2 = LVT::LVT_NONE;

	res_reg = L"A0";
	if(cmd.args[2][0].type == B1Types::B1T_STRING || cmd.args[2].size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		res_reg = _S0_reg;
	}

	auto err1 = rv32_load(arg1, com_type, LVT::LVT_IMMVAL, val1, &vt1);
	auto err2 = rv32_load(arg2, com_type, LVT::LVT_IMMVAL, val2, &vt2);

	// one or both args are imm. values
	if(err1 == C1_T_ERROR::C1_RES_OK && err2 == C1_T_ERROR::C1_RES_OK)
	{
		add_op(*_curr_code_sec, L"LI " + res_reg + L", " + val1 + L" " + asm_imm_op + L" " + val2, false);
	}
	else
	if(err1 == C1_T_ERROR::C1_RES_OK)
	{
		val2 = res_reg;

		err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val2, &vt2);
		if(err2 != C1_T_ERROR::C1_RES_OK)
		{
			return err2;
		}
		add_op(*_curr_code_sec, inst + L"I " + res_reg + L", " + val2 + L", " + val1, false);
	}
	else
	if(err2 == C1_T_ERROR::C1_RES_OK)
	{
		val1 = res_reg;

		err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
		add_op(*_curr_code_sec, inst + L"I " + res_reg + L", " + val1 + L", " + val2, false);
	}
	else
	{
		if(B1CUtils::is_fn_arg(arg1[0].value))
		{
			val2 = res_reg;

			err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}
			err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
		else
		if(B1CUtils::is_fn_arg(arg2[0].value))
		{
			val1 = res_reg;

			err1 = rv32_load(arg1, com_type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
			err2 = rv32_load(arg2, com_type, LVT::LVT_REGARG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
		else
		{
			RV32_USES_REG(_S0_reg);
			val2 = _S0_reg;
			val1 = L"A0";

			err2 = rv32_load(arg2, com_type, LVT::LVT_REG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}
			err1 = rv32_load(arg1, com_type, LVT::LVT_REG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
	}

	if(cmd.args[2][0].type == B1Types::B1T_STRING)
	{
		rv32_cvt_num_types(com_type, res_reg);

		err1 = rv32_cvt_to_string(com_type, res_reg, false);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
	}
	else
	if(com_type != cmd.args[2][0].type &&
		(
			(com_type == B1Types::B1T_BYTE) ||
			((com_type == B1Types::B1T_INT || com_type == B1Types::B1T_WORD) && cmd.args[2][0].type == B1Types::B1T_LONG)
		)
	)
	{
		rv32_cvt_num_types(com_type, res_reg);
	}

	err1 = rv32_store(cmd.args[2], res_reg);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	return C1_T_ERROR::C1_RES_OK;
}

// shift operations
C1_T_ERROR C1RV32Compiler::rv32_shift_op(const B1_CMP_CMD &cmd)
{
	std::wstring val1, val2, res_reg;

	B1_CMP_ARG arg1 = cmd.args[0];
	B1_CMP_ARG arg2 = cmd.args[1];

	if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	std::wstring inst;
	if(cmd.cmd == L"<<")
	{
		inst = L"SLL";
	}
	else
	if(cmd.cmd == L">>")
	{
		if(arg1[0].type == B1Types::B1T_BYTE || arg1[0].type == B1Types::B1T_WORD)
		{
			inst = L"SRL";
		}
		else
		{
			inst = L"SRA";
		}
	}
	else
	{
		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	LVT vt1 = LVT::LVT_NONE, vt2 = LVT::LVT_NONE;

	res_reg = L"A0";
	if(cmd.args[2][0].type == B1Types::B1T_STRING || cmd.args[2].size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		res_reg = _S0_reg;
	}

	auto err1 = rv32_load(arg1, arg1[0].type, LVT::LVT_IMMVAL, val1, &vt1);
	auto err2 = rv32_load(arg2, arg2[0].type, LVT::LVT_IMMVAL, val2, &vt2);

	// one or both args are imm. values
	if(err1 == C1_T_ERROR::C1_RES_OK && err2 == C1_T_ERROR::C1_RES_OK)
	{
		add_op(*_curr_code_sec, L"LI " + res_reg + L", " + val1 + L" " + cmd.cmd + L" " + val2, false);
	}
	else
	if(err2 == C1_T_ERROR::C1_RES_OK)
	{
		val1 = res_reg;

		err1 = rv32_load(arg1, arg1[0].type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
		add_op(*_curr_code_sec, inst + L"I " + res_reg + L", " + val1 + L", " + val2, false);
	}
	else
	{
		if(B1CUtils::is_fn_arg(arg1[0].value))
		{
			val2 = res_reg;

			err2 = rv32_load(arg2, arg2[0].type, LVT::LVT_REGARG | LVT::LVT_REG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}
			err1 = rv32_load(arg1, arg1[0].type, LVT::LVT_REGARG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
		else
		if(B1CUtils::is_fn_arg(arg2[0].value))
		{
			val1 = res_reg;

			err1 = rv32_load(arg1, arg1[0].type, LVT::LVT_REGARG | LVT::LVT_REG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
			err2 = rv32_load(arg2, arg2[0].type, LVT::LVT_REGARG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
		else
		{
			RV32_USES_REG(_S0_reg);
			val2 = _S0_reg;
			val1 = L"A0";

			err2 = rv32_load(arg2, arg2[0].type, LVT::LVT_REG, val2, &vt2);
			if(err2 != C1_T_ERROR::C1_RES_OK)
			{
				return err2;
			}
			err1 = rv32_load(arg1, arg1[0].type, LVT::LVT_REG, val1, &vt1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			add_op(*_curr_code_sec, inst + L" " + res_reg + L", " + val1 + L", " + val2, false);
		}
	}

	if(cmd.args[2][0].type == B1Types::B1T_STRING)
	{
		rv32_cvt_num_types(arg1[0].type, res_reg);

		err1 = rv32_cvt_to_string(arg1[0].type, res_reg, false);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
	}
	else
	if(arg1[0].type != cmd.args[2][0].type &&
		(
			(arg1[0].type == B1Types::B1T_BYTE) ||
			((arg1[0].type == B1Types::B1T_INT || arg1[0].type == B1Types::B1T_WORD) && cmd.args[2][0].type == B1Types::B1T_LONG)
		)
	)
	{
		rv32_cvt_num_types(arg1[0].type, res_reg);
	}

	err1 = rv32_store(cmd.args[2], res_reg);
	if(err1 != C1_T_ERROR::C1_RES_OK)
	{
		return err1;
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_num_cmp_op_tst_zero_imm(const B1_CMP_ARG &arg, B1Types com_type, LVT req_valtype, std::wstring &reg)
{
	std::wstring val = reg;
	LVT rvt = LVT::LVT_NONE;

	auto err = rv32_load(arg, com_type, req_valtype, val, &rvt);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}
	if(rvt == LVT::LVT_IMMVAL)
	{
		std::wstring postfix, numstr;

		auto pos = val.rfind(L'.');
		if(pos != std::wstring::npos)
		{
			postfix = val.substr(pos + 1);
			numstr = val.substr(0, pos);
		}
		else
		{
			numstr = val;
		}

		int32_t n = 0;
		if(Utils::str2int32(numstr, n) == B1_RES_OK)
		{
			auto err = _global_settings.ProcessNumPostfix(postfix, n);
			if(err == B1_RES_OK && n == 0)
			{
				reg = L"ZERO";
				return C1_T_ERROR::C1_RES_OK;
			}
		}

		add_op(*_curr_code_sec, L"LI " + reg + L", " + val, false);
	}

	return C1_T_ERROR::C1_RES_OK;
}

// numeric comparison operations: just loads operands in A0 and T1/S0 registers
C1_T_ERROR C1RV32Compiler::rv32_num_cmp_op(const B1_CMP_CMD &cmd)
{
	B1Types com_type = B1Types::B1T_UNKNOWN;
	std::wstring val1, val2;
	bool comp = false;
	bool is_volatile = false;

	auto err = B1CUtils::get_com_type(cmd.args[0][0].type, cmd.args[1][0].type, com_type, comp);
	if(err != B1_RES_OK)
	{
		return static_cast<C1_T_ERROR>(err);
	}

	B1_CMP_ARG arg1;
	B1_CMP_ARG arg2;

	if(cmd.cmd == L">" || cmd.cmd == L"<=")
	{
		// change order and use other comparison operators
		arg1 = cmd.args[1];
		arg2 = cmd.args[0];
		_cmp_op = (cmd.cmd == L">") ? L"<" : L">=";
	}
	else
	{
		arg1 = cmd.args[0];
		arg2 = cmd.args[1];
		_cmp_op = cmd.cmd;
	}

	if(arg1[0].type == B1Types::B1T_STRING || arg2[0].type == B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	if(rv32_is_reg_saved(_S0_reg))
	{
		_cmp_reg1 = _S0_reg;
		auto err1 = rv32_num_cmp_op_tst_zero_imm(arg1, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg1);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}

		_cmp_reg2 = L"A0";
		err1 = rv32_num_cmp_op_tst_zero_imm(arg2, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg2);
		if(err1 != C1_T_ERROR::C1_RES_OK)
		{
			return err1;
		}
	}
	else
	{
		_cmp_reg1 = L"T1";
		_cmp_reg2 = L"A0";

		auto err1 = rv32_load(arg1, com_type, LVT::LVT_IMMVAL | LVT::LVT_MEMREF | LVT::LVT_STKREF, val1);
		auto err2 = rv32_load(arg2, com_type, LVT::LVT_IMMVAL | LVT::LVT_MEMREF | LVT::LVT_STKREF, val2);
		if(B1CUtils::is_fn_arg(arg1[0].value))
		{
			err1 = C1_T_ERROR::C1_RES_OK;
		}
		if(B1CUtils::is_fn_arg(arg2[0].value))
		{
			err2 = C1_T_ERROR::C1_RES_OK;
		}

		if(err2 == C1_T_ERROR::C1_RES_OK)
		{
			err1 = rv32_num_cmp_op_tst_zero_imm(arg1, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			err1 = rv32_num_cmp_op_tst_zero_imm(arg2, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg2);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
		}
		else
		if(err1 == C1_T_ERROR::C1_RES_OK)
		{
			err1 = rv32_num_cmp_op_tst_zero_imm(arg2, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg2);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			err1 = rv32_num_cmp_op_tst_zero_imm(arg1, com_type, LVT::LVT_IMMVAL | LVT::LVT_REG, _cmp_reg1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
		}
		else
		{
			val1 = _cmp_reg2;
			auto err1 = rv32_load(arg1, com_type, LVT::LVT_REG, val1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			std::wstring reg1id;
			err1 = rv32_push_reg(_cmp_reg2, reg1id);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			val2 = _cmp_reg2;
			err1 = rv32_load(arg2, com_type, LVT::LVT_REG, val2);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}

			err1 = rv32_pop_reg(reg1id, _cmp_reg1);
			if(err1 != C1_T_ERROR::C1_RES_OK)
			{
				return err1;
			}
		}
	}

	_cmp_active = true;
	_cmp_type = com_type;

	return C1_T_ERROR::C1_RES_OK;
}

// string comparison operations
C1_T_ERROR C1RV32Compiler::rv32_str_cmp_op(const B1_CMP_CMD &cmd)
{
	B1_CMP_ARG arg1;
	B1_CMP_ARG arg2;

	if(cmd.cmd == L">" || cmd.cmd == L"<=")
	{
		// change order and use other comparison operators
		arg1 = cmd.args[1];
		arg2 = cmd.args[0];
		_cmp_op = (cmd.cmd == L">") ? L"<" : L">=";
	}
	else
	{
		arg1 = cmd.args[0];
		arg2 = cmd.args[1];
		_cmp_op = cmd.cmd;
	}

	if(arg1[0].type != B1Types::B1T_STRING && arg2[0].type != B1Types::B1T_STRING)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	RV32_USES_REG(L"A1");
	RV32_USES_REG(L"A2");
	RV32_USES_REG(L"RA");

	std::wstring reg1 = L"A1";
	std::wstring A1id;
	bool use_S0_reg = rv32_is_reg_saved(_S0_reg);

	if(use_S0_reg)
	{
		reg1 = _S0_reg;
	}

	auto err = rv32_load(arg1, B1Types::B1T_STRING, LVT::LVT_REG, reg1);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(!use_S0_reg)
	{
		err = rv32_push_reg(L"A1", A1id);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	std::wstring reg2 = L"A2";
	err = rv32_load(arg2, B1Types::B1T_STRING, LVT::LVT_REG, reg2);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(use_S0_reg)
	{
		add_op(*_curr_code_sec, L"MV A1, " + _S0_reg, false);
	}
	else
	{
		err = rv32_pop_reg(A1id, L"A1");
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	add_call_op(L"__LIB_STR_CMP");

	_cmp_active = true;
	_cmp_type = B1Types::B1T_STRING;
	_cmp_reg1 = L"A0";
	_cmp_reg2.clear();

	return C1_T_ERROR::C1_RES_OK;
}

// stores address of the specified array element in A1 and data length in A2
C1_T_ERROR C1RV32Compiler::rv32_load_ptr(const B1_CMP_ARG &first, const B1_CMP_ARG &count)
{
	const auto it = _mem_areas.find(first[0].value);
	bool is_ma = it != _mem_areas.cend();
	const B1_CMP_VAR *var = nullptr;

	if(is_ma)
	{
		var = &(it->second);
	}
	else
	{
		var = &(_vars.find(first[0].value)->second);
	}

	if(var->dim_num != 1)
	{
		return static_cast<C1_T_ERROR>(B1_RES_EWRARGCNT);
	}
	if(var->type != B1Types::B1T_BYTE)
	{
		return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
	}

	if(!is_ma)
	{
		// allocate array of default size if necessary
		auto err = rv32_arr_alloc_def(*var);
		if(err != static_cast<C1_T_ERROR>(B1_RES_OK))
		{
			return err;
		}

		_req_symbols.insert(first[0].value);
	}

	// calculate memory offset
	// request immediate offset value if LVT_MEMREF is the only option
	bool imm_offset = false;
	int32_t offset = 0;
	auto err = rv32_arr_offset(first, imm_offset, offset, L"A0");
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	const auto rv = is_ma ? (var->use_symbol ? var->symbol : std::to_wstring(var->address)) : (var->use_symbol ? var->symbol : first[0].value);

	std::wstring addr_reg = L"A1";
	std::wstring count_reg = L"A2";

	RV32_USES_REG(L"A1");
	RV32_USES_REG(L"A2");

	if(count.size() != 1)
	{
		RV32_USES_REG(_S0_reg);
		addr_reg = _S0_reg;
	}

	if(is_ma)
	{
		if(imm_offset)
		{
			add_op(*_curr_code_sec, L"LA " + addr_reg + L", " + rv + L" + " + Utils::str_tohex16(offset), false);
		}
		else
		{
			add_op(*_curr_code_sec, L"ADDI " + addr_reg + L", " + addr_reg + L", " + rv, false);
		}
	}
	else
	{
		if(imm_offset)
		{
			add_op(*_curr_code_sec, L"LW " + addr_reg + L", " + rv, var->is_volatile);
			if(offset != 0)
			{
				add_op(*_curr_code_sec, L"ADDI " + addr_reg + L", " + addr_reg + L", " + Utils::str_tohex16(offset), false);
			}
		}
		else
		{
			add_op(*_curr_code_sec, L"LW A0, " + rv, var->is_volatile);
			add_op(*_curr_code_sec, L"ADD " + addr_reg + L", " + addr_reg + L", A0", false);
		}
	}

	LVT valtype = LVT::LVT_NONE;
	err = rv32_load(count, B1Types::B1T_LONG, LVT::LVT_REG, count_reg);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(addr_reg != L"A1")
	{
		add_op(*_curr_code_sec, L"MV A1, " + addr_reg, false);
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_write_ioctl_fn(const B1_CMP_ARG &arg, const std::wstring &ret_reg)
{
	auto dev_name = _global_settings.GetIoDeviceName(arg[1].value.substr(1, arg[1].value.length() - 2));
	auto cmd_name = arg[2].value.substr(1, arg[2].value.length() - 2);
	Settings::IoCmd iocmd;
	if(!_global_settings.GetIoCmd(dev_name, cmd_name, iocmd))
	{
		return C1_T_ERROR::C1_RES_EUNKIODEV;
	}

	auto file_name = iocmd.file_name;
	if(file_name.empty())
	{
		file_name = L"__LIB_" + dev_name + L"_" + std::to_wstring(iocmd.id) + ((iocmd.call_type == Settings::IoCmd::IoCmdCallType::CT_CALL) ? L"_CALL" : L"_INL");
	}

	if(iocmd.call_type == Settings::IoCmd::IoCmdCallType::CT_CALL)
	{
		RV32_USES_REG(L"RA");
		add_call_op(file_name);

		if(ret_reg != L"A0")
		{
			add_op(*_curr_code_sec, L"MV " + ret_reg + L", A0", false);
		}
	}
	else
	{
		// inline code
		std::map<std::wstring, std::wstring> params =
		{
			{ L"DEV_NAME", dev_name },
			{ L"ID", std::to_wstring(iocmd.id) },
			{ L"CMD_NAME", cmd_name },
			{ L"RET_REG", ret_reg },
		};

		auto err = load_inline(0, file_name, end(), params, nullptr, true);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}

		err = write_inline_asm_cmd(back());
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}

		pop_back();
	}

	return C1_T_ERROR::C1_RES_OK;
}

// on return cmd_it is set on the last processed cmd
C1_T_ERROR C1RV32Compiler::rv32_write_ioctl(iterator &cmd_it)
{
	std::wstring dev_name;
	std::wstring cmd_name;
	int32_t id = -1;
	auto data_type = B1Types::B1T_UNKNOWN;
	bool pre_cmd = false; // command(-s) with predefined value(-s)
	int32_t mask = 0;
	int32_t value = 0;
	std::wstring str_value;
	bool accepts_data = false;
	auto call_type = Settings::IoCmd::IoCmdCallType::CT_CALL;
	auto code_place = Settings::IoCmd::IoCmdCodePlacement::CP_CURR_POS;
	std::wstring file_name;
	int32_t ioctl_num = 1;
	LVT res_lvt = LVT::LVT_NONE;
	std::vector<int32_t> more_masks;
	std::vector<int32_t> more_values;

	while(true)
	{
		auto *cmd = &*cmd_it;
		if(cmd->cmd != L"IOCTL")
		{
			if(id < 0)
			{
				return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
			}

			cmd_it--;
			break;
		}

		auto dev_name1 = _global_settings.GetIoDeviceName(cmd->args[0][0].value.substr(1, cmd->args[0][0].value.length() - 2));
		if(id < 0)
		{
			dev_name = dev_name1;
		}
		else
		{
			if(dev_name != dev_name1)
			{
				cmd_it--;
				break;
			}
		}

		auto tmp_cmd_name = cmd->args[1][0].value.substr(1, cmd->args[1][0].value.length() - 2);
		Settings::IoCmd iocmd;
		if(!_global_settings.GetIoCmd(dev_name, tmp_cmd_name, iocmd))
		{
			return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
		}

		if(cmd_name.empty())
		{
			cmd_name = tmp_cmd_name;
		}

		if(id >= 0 && id != iocmd.id)
		{
			cmd_it--;
			break;
		}

		if(_out_src_lines)
		{
			_comment = Utils::str_trim(_src_lines[cmd_it->src_line_id]);
		}

		if(!iocmd.accepts_data)
		{
			id = iocmd.id;
			accepts_data = false;
			call_type = iocmd.call_type;
			file_name = iocmd.file_name;
			code_place = iocmd.code_place;
			break;
		}

		if(cmd_it->args.size() != 3)
		{
			return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
		}

		if(!iocmd.predef_only)
		{
			id = iocmd.id;
			accepts_data = true;
			data_type = iocmd.data_type;
			call_type = iocmd.call_type;
			code_place = iocmd.code_place;
			file_name = iocmd.file_name;

			if(iocmd.data_type == B1Types::B1T_LABEL || iocmd.data_type == B1Types::B1T_VARREF || iocmd.data_type == B1Types::B1T_TEXT)
			{
				str_value = cmd->args[2][0].value;
			}
			else
			{
				LVT req_lvt = LVT::LVT_REG;

				if(iocmd.call_type == Settings::IoCmd::IoCmdCallType::CT_INL)
				{
					req_lvt |= LVT::LVT_REGARG;

					if(iocmd.extra_data.find(L'I') != std::wstring::npos)
					{
						req_lvt |= LVT::LVT_IMMVAL;
					}
					if(iocmd.extra_data.find(L'M') != std::wstring::npos)
					{
						req_lvt |= LVT::LVT_MEMREF;
					}
					if(iocmd.extra_data.find(L'S') != std::wstring::npos)
					{
						req_lvt |= LVT::LVT_STKREF;
					}

					str_value = L"A0";
				}
				else
				{
					RV32_USES_REG(L"A1");
					str_value = L"A1";
				}

				auto err = rv32_load(cmd_it->args[2], iocmd.data_type, req_lvt, str_value, &res_lvt);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			break;
		}

		auto val = iocmd.values.find(cmd->args[2][0].value.substr(1, cmd->args[2][0].value.length() - 2));
		if(val == iocmd.values.end())
		{
			return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
		}

		if(id < 0)
		{
			// the first cmd
			id = iocmd.id;

			// predefined values cannot be strings at the moment
			if(iocmd.data_type == B1Types::B1T_STRING)
			{
				return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
			}

			str_value = val->second;

			if(!iocmd.more_masks.empty())
			{
				std::vector<std::wstring> values;
				Utils::str_split(str_value, L"+", values);
				str_value = values[0];

				for(auto i = 0; i < iocmd.more_masks.size(); i++)
				{
					more_masks.push_back(iocmd.more_masks[i].second);
					value = 0;
					if(i + 1 < values.size())
					{
						auto err = Utils::str2int32(values[i + 1], value);
						if(err != B1_RES_OK)
						{
							return static_cast<C1_T_ERROR>(err);
						}
					}
					more_values.push_back(value);
				}
			}

			auto err = Utils::str2int32(str_value, value);
			if(err != B1_RES_OK)
			{
				return static_cast<C1_T_ERROR>(err);
			}

			pre_cmd = true;
			data_type = iocmd.data_type;
			mask = iocmd.mask;
			accepts_data = true;
			call_type = iocmd.call_type;
			code_place = iocmd.code_place;
			file_name = iocmd.file_name;

			// no mask
			if(mask == 0)
			{
				break;
			}
		}
		else
		{
			int32_t n;

			str_value = val->second;

			if(!iocmd.more_masks.empty())
			{
				if(iocmd.more_masks.size() != more_masks.size())
				{
					return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
				}

				std::vector<std::wstring> values;
				Utils::str_split(str_value, L"+", values);
				str_value = values[0];

				for(auto i = 0; i < iocmd.more_masks.size(); i++)
				{
					more_masks[i] |= iocmd.more_masks[i].second;

					n = 0;
					if(i + 1 < values.size())
					{
						auto err = Utils::str2int32(values[i + 1], n);
						if(err != B1_RES_OK)
						{
							return static_cast<C1_T_ERROR>(err);
						}
					}
					more_values[i] = (more_values[i] & ~iocmd.more_masks[i].second) | n;
				}
			}

			auto err = Utils::str2int32(str_value, n);
			if(err != B1_RES_OK)
			{
				return static_cast<C1_T_ERROR>(err);
			}

			mask |= iocmd.mask;
			value = (value & ~iocmd.mask) | n;
			ioctl_num++;
		}

		if(std::next(cmd_it) == cend())
		{
			break;
		}

		cmd_it++;
	}

	bool is_static = true;

	if(data_type == B1Types::B1T_VARREF)
	{
		auto v = _mem_areas.find(str_value);
		if(v == _mem_areas.cend())
		{
			v = _vars.find(str_value);
			if(v != _vars.cend())
			{
				is_static = (v->second.dim_num == 0) || v->second.is_const;
				if(v->second.use_symbol)
				{
					str_value = v->second.symbol;
				}
			}

			_req_symbols.insert(str_value);
		}
		else
		{
			if(!v->second.use_symbol)
			{
				str_value = std::to_wstring(v->second.address);
			}
		}
	}

	if(call_type == Settings::IoCmd::IoCmdCallType::CT_CALL)
	{
		if(file_name.empty())
		{
			file_name = L"__LIB_" + dev_name + L"_" + std::to_wstring(id) + L"_CALL";
		}

		if(pre_cmd)
		{
			if(data_type == B1Types::B1T_STRING)
			{
				// predefined values cannot be strings at the moment
				return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
			}

			RV32_USES_REG(L"A1");

			add_op(*_curr_code_sec, L"LI A1, " + std::to_wstring(value), false);
			if(mask != 0)
			{
				RV32_USES_REG(L"A2");

				add_op(*_curr_code_sec, L"LI A2, " + std::to_wstring(mask), false);
			}
		}
		else
		if(data_type == B1Types::B1T_LABEL)
		{
			RV32_USES_REG(L"A1");

			// function call with an argument of B1T_LABEL type
			add_op(*_curr_code_sec, L"LA A1, " + str_value, false);
		}
		else
		if(data_type == B1Types::B1T_VARREF)
		{
			RV32_USES_REG(L"A1");

			// function call with an argument of B1T_VARREF type

			if(is_static)
			{
				add_op(*_curr_code_sec, L"LA A1, " + str_value, false);
			}
			else
			{
				add_op(*_curr_code_sec, L"LW A1, " + str_value, false);
			}
		}

		RV32_USES_REG(L"RA");
		add_call_op(file_name);
	}
	else
	{
		if(data_type == B1Types::B1T_VARREF && !is_static)
		{
			return C1_T_ERROR::C1_RES_ENOTIMP;
		}

		if(file_name.empty())
		{
			file_name = L"__LIB_" + dev_name + L"_" + std::to_wstring(id) + L"_INL";
		}

		const std::wstring arg_type = (!pre_cmd && res_lvt != LVT::LVT_NONE) ? (res_lvt == LVT::LVT_IMMVAL ? L"I" : res_lvt == LVT::LVT_MEMREF ? L"M" : res_lvt == LVT::LVT_STKREF ? L"S" : L"R") : L"";

		std::wstring value_reg;

		if(arg_type == L"R")
		{
			value_reg = str_value;
			str_value.clear();
		}

		// inline code
		std::map<std::wstring, std::wstring> params =
		{
			{ L"ARG_TYPE", arg_type },
			{ L"VALUE", (data_type == B1Types::B1T_LABEL || data_type == B1Types::B1T_VARREF || data_type == B1Types::B1T_TEXT || !arg_type.empty()) ? str_value : std::to_wstring(value) },
			{ L"VALUE_REG", value_reg },
			{ L"MASK", std::to_wstring(mask) },
			{ L"DEV_NAME", dev_name },
			{ L"ID", std::to_wstring(id) },
			{ L"CALL_TYPE", L"INL"},
			{ L"IOCTL_NUM", std::to_wstring(ioctl_num) },
			{ L"CMD_NAME", cmd_name },
		};

		for(auto i = 0; i < more_values.size(); i++)
		{
			params.emplace(std::make_pair(L"MASK" + std::to_wstring(i), Utils::str_tohex32(more_masks[i])));
			params.emplace(std::make_pair(L"VALUE" + std::to_wstring(i), Utils::str_tohex32(more_values[i])));
		}

		if(code_place == Settings::IoCmd::IoCmdCodePlacement::CP_CURR_POS)
		{
			auto saved_it = cmd_it++;
			auto err = load_inline(0, file_name, cmd_it, params, &*saved_it);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
			cmd_it = saved_it;
		}
		else
		{
			// the file name will be used later when calling load_inline function
			params[L"FILE_NAME"] = file_name;

			// Settings::IoCmd::IoCmdCodePlacement::CP_END: placement after END statement
			_end_placement.push_back(std::make_pair(cmd_it, params));
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_ret_stmt(int32_t ret_op_index, const std::wstring &ret_label_name, bool is_last)
{
	auto insert_at = std::next(_curr_code_sec->cbegin(), ret_op_index);

	if(is_last)
	{
		if(!ret_label_name.empty())
		{
			add_lbl(*_curr_code_sec, insert_at, ret_label_name, false);
		}

		// release strings passed as arguments
		if(!_curr_udef_str_arg_indexes.empty())
		{
			RV32_USES_REG(L"A1");
			RV32_USES_REG(L"RA");

			std::wstring A0id;
			auto err = rv32_push_reg(L"A0", A0id, insert_at);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			for(auto i:_curr_udef_str_arg_indexes)
			{
				err = rv32_restore_reg(L"A" + std::to_wstring(i + 1), insert_at, L"A1");
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				add_call_op(insert_at, L"__LIB_STR_RLS");
			}

			err = rv32_pop_reg(A0id, L"A0", insert_at);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}

		auto ss = _stack.size();

		if(ss != 0)
		{
			
			if(ss % 4 != 0)
			{
				ss += (4 - ss % 4);
			}

			auto err = rv32_restore_all_regs(insert_at);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}
		}

		ss *= 4;

		if(_int_handler)
		{
			add_op(*_curr_code_sec, insert_at, L"LW A0, " + std::to_wstring(ss) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"LW T0, " + std::to_wstring(ss + 4) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"LW T1, " + std::to_wstring(ss + 8) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"LW T2, " + std::to_wstring(ss + 12) + L"(SP)", false);
			ss += 4 * 4;
			if(!_global_settings.GetEmbedded())
			{
				add_op(*_curr_code_sec, insert_at, L"LW T3, " + std::to_wstring(ss) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T4, " + std::to_wstring(ss + 4) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T5, " + std::to_wstring(ss + 8) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T6, " + std::to_wstring(ss + 12) + L"(SP)", false);
				ss += 4 * 4;
			}
		}

		if(ss != 0)
		{
			add_op(*_curr_code_sec, insert_at, L"ADDI SP, SP, " + std::to_wstring(ss), false);
		}

		if(_int_handler)
		{
			add_op(*_curr_code_sec, insert_at, L"MRET", false);
		}
		else
		{
			add_op(*_curr_code_sec, insert_at, _ret_stmt, false);
		}

		_curr_udef_str_arg_indexes.clear();
	}
	else
	{
		if(_stack.size() == 0)
		{
			if(_int_handler)
			{
				auto ss = _stack.size(); // 0
				add_op(*_curr_code_sec, insert_at, L"LW A0, " + std::to_wstring(ss) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T0, " + std::to_wstring(ss + 4) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T1, " + std::to_wstring(ss + 8) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"LW T2, " + std::to_wstring(ss + 12) + L"(SP)", false);
				ss += 4 * 4;
				if(!_global_settings.GetEmbedded())
				{
					add_op(*_curr_code_sec, insert_at, L"LW T3, " + std::to_wstring(ss) + L"(SP)", false);
					add_op(*_curr_code_sec, insert_at, L"LW T4, " + std::to_wstring(ss + 4) + L"(SP)", false);
					add_op(*_curr_code_sec, insert_at, L"LW T5, " + std::to_wstring(ss + 8) + L"(SP)", false);
					add_op(*_curr_code_sec, insert_at, L"LW T6, " + std::to_wstring(ss + 12) + L"(SP)", false);
					ss += 4 * 4;
				}
				add_op(*_curr_code_sec, insert_at, L"ADDI SP, SP, " + std::to_wstring(ss), false);

				add_op(*_curr_code_sec, insert_at, L"MRET", false);
			}
			else
			{
				add_op(*_curr_code_sec, insert_at, _ret_stmt, false);
			}
		}
		else
		{
			add_op(*_curr_code_sec, insert_at, L"J " + ret_label_name, false);
		}
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::rv32_init_stack(bool is_sub_next)
{
	auto stack_size = _stack.size();

	if(stack_size % 4 != 0)
	{
		stack_size += (4 - stack_size % 4);
	}
	stack_size *= 4;

	std::wstring ret_lbl_name;

	if(_ret_indexes.size() > 1)
	{
		ret_lbl_name = emit_label(true);
	}

	for(int32_t i = _ret_indexes.size() - 1; i >= 0; i--)
	{
		auto err = rv32_ret_stmt(_ret_indexes[i], ret_lbl_name, (i == _ret_indexes.size() - 1));
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}

	if(!_stack_sub && stack_size > 0)
	{
		add_op(*_curr_code_sec, L"ADDI SP, SP, " + std::to_wstring(stack_size), false);
	}

	if(stack_size > 0 || _int_handler)
	{
		size_t I_regs_size = 0;
		if(_int_handler)
		{
			stack_size += 4 * 4;
			if(!_global_settings.GetEmbedded())
			{
				I_regs_size = 4 * 4;
			}
		}

		auto insert_at = std::next(_curr_code_sec->cbegin(), _stk_alloc_op_index);
		_stk_alloc_op_index = -1;
		add_op(*_curr_code_sec, insert_at, L"ADDI SP, SP, -" + std::to_wstring(stack_size + I_regs_size), false);
		auto si = _stack.cbegin();
		for(int i = 0; i < _stack.size(); i++, si++)
		{
			if(si->second)
			{
				add_op(*_curr_code_sec, insert_at, L"SW " + si->first.value + L", " + std::to_wstring(i * 4) + L"(SP)", false);
			}
		}

		if(_int_handler)
		{
			add_op(*_curr_code_sec, insert_at, L"SW A0, " + std::to_wstring(stack_size - 16) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"SW T0, " + std::to_wstring(stack_size - 12) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"SW T1, " + std::to_wstring(stack_size - 8) + L"(SP)", false);
			add_op(*_curr_code_sec, insert_at, L"SW T2, " + std::to_wstring(stack_size - 4) + L"(SP)", false);
			if(!_global_settings.GetEmbedded())
			{
				add_op(*_curr_code_sec, insert_at, L"SW T3, " + std::to_wstring(stack_size + I_regs_size - 16) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"SW T4, " + std::to_wstring(stack_size + I_regs_size - 12) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"SW T5, " + std::to_wstring(stack_size + I_regs_size - 8) + L"(SP)", false);
				add_op(*_curr_code_sec, insert_at, L"SW T6, " + std::to_wstring(stack_size + I_regs_size - 4) + L"(SP)", false);
			}
		}
	}

	_stack_sub = is_sub_next;
	_stack.clear();
	_stack_offset.clear();
	_ret_indexes.clear();
	_stk_alloc_op_index = _curr_code_sec->size();

	return C1_T_ERROR::C1_RES_OK;
}

// on return cmd_it is set on the last processed cmd
C1_T_ERROR C1RV32Compiler::rv32_write_read(iterator &cmd_it)
{
	int32_t read_num = 0;
	std::wstring name_space;
	const_iterator start = cmd_it;

	while(true)
	{
		auto &cmd = *cmd_it;
		if(cmd.cmd != L"READ")
		{
			if(read_num == 0)
			{
				return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
			}

			cmd_it--;
			break;
		}

		if(read_num == 0)
		{
			name_space = cmd.args[0][0].value;

			if(_data_stmts.find(name_space) == _data_stmts.end())
			{
				return C1_T_ERROR::C1_RES_ENODATA;
			}
		}
		else
		{
			if(name_space != cmd.args[0][0].value)
			{
				cmd_it--;
				break;
			}
		}
		
		read_num++;

		if(std::next(cmd_it) == cend())
		{
			break;
		}

		cmd_it++;
	}

	name_space = name_space.empty() ? std::wstring() : (name_space + L"::");

	if(read_num == 1)
	{
		auto &cmd = *start;
		const std::wstring dat_ptr_reg = L"T1";
		std::wstring reg = L"A0";
		int32_t data_read_size = 0;

		if(_out_src_lines)
		{
			_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
		}

		if(cmd.args[1].size() != 1)
		{
			reg = _S0_reg;
			RV32_USES_REG(_S0_reg);
		}

		// load value
		add_op(*_curr_code_sec, L"LW " + dat_ptr_reg + L", " + name_space + L"__DAT_PTR", false);

		if(cmd.args[1][0].type == B1Types::B1T_BYTE)
		{
#ifdef C1_DAT_STORE_BYTE_AS_WORD
			add_op(*_curr_code_sec, L"LBU " + reg + L", 0(" + dat_ptr_reg + L")", false);
			data_read_size = 2;
#else
			add_op(*_curr_code_sec, L"LBU " + reg + L", 0(" + dat_ptr_reg + L")", false);
			data_read_size = 1;
#endif
		}
		else
		if(cmd.args[1][0].type == B1Types::B1T_INT || cmd.args[1][0].type == B1Types::B1T_WORD)
		{
			add_op(*_curr_code_sec, L"LBU A0, 1(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
			add_op(*_curr_code_sec, L"LBU T2, 0(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"OR " + reg + L", A0, T2", false);
			//if(cmd.args[1][0].type == B1Types::B1T_INT)
			//{
			//	// 16-bit -> 32-bit sign extension
			//	add_op(*_curr_code_sec, L"SLLI " + reg + L", " + reg + L", 16", false);
			//	add_op(*_curr_code_sec, L"SRAI " + reg + L", " + reg + L", 16", false);
			//}

			data_read_size = 2;
		}
		else
		{
			// LONG or STRING
			add_op(*_curr_code_sec, L"LBU A0, 3(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
			add_op(*_curr_code_sec, L"LBU T2, 2(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"OR A0, A0, T2", false);
			add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
			add_op(*_curr_code_sec, L"LBU T2, 1(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"OR A0, A0, T2", false);
			add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
			add_op(*_curr_code_sec, L"LBU T2, 0(" + dat_ptr_reg + L")", false);
			add_op(*_curr_code_sec, L"OR " + reg + L", A0, T2", false);

			data_read_size = 4;
		}

		add_op(*_curr_code_sec, L"ADDI " + dat_ptr_reg + L", " + dat_ptr_reg + L", " + std::to_wstring(data_read_size), false);
		add_op(*_curr_code_sec, L"SW " + dat_ptr_reg + L", " + name_space + L"__DAT_PTR", false);

		_req_symbols.insert(name_space + L"__DAT_PTR");
		update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);
		update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);

		// store value
		auto err = rv32_store(cmd.args[1], reg);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			return err;
		}
	}
	else
	{
		int32_t data_read_size = 0;

		RV32_USES_REG(_S0_reg);

		add_op(*_curr_code_sec, L"LW " + _S0_reg + L", " + name_space + L"__DAT_PTR", false);

		for(auto i = 0; i < read_num; i++, start++)
		{
			auto &cmd = *start;

			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			std::wstring reg = L"A0";
			if(cmd.args[1].size() != 1)
			{
				reg = _S0_reg;
			}

			// load value
			if(cmd.args[1][0].type == B1Types::B1T_BYTE)
			{
	#ifdef C1_DAT_STORE_BYTE_AS_WORD
				add_op(*_curr_code_sec, L"LBU " + reg + L", " + std::to_wstring(data_read_size) + L"(" + dat_ptr_reg + L")", false);
				data_read_size += 2;
	#else
				add_op(*_curr_code_sec, L"LBU " + reg + L", " + std::to_wstring(data_read_size) + L"(" + _S0_reg + L")", false);
				data_read_size += 1;
	#endif
			}
			else
			if(cmd.args[1][0].type == B1Types::B1T_INT || cmd.args[1][0].type == B1Types::B1T_WORD)
			{
				add_op(*_curr_code_sec, L"LBU A0, " + std::to_wstring(data_read_size + 1) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
				add_op(*_curr_code_sec, L"LBU T2, " + std::to_wstring(data_read_size) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"OR " + reg + L", A0, T2", false);
				//if(cmd.args[1][0].type == B1Types::B1T_INT)
				//{
				//	// 16-bit -> 32-bit sign extension
				//	add_op(*_curr_code_sec, L"SLLI " + reg + L", " + reg + L", 16", false);
				//	add_op(*_curr_code_sec, L"SRAI " + reg + L", " + reg + L", 16", false);
				//}

				data_read_size += 2;
			}
			else
			{
				// LONG or STRING
				add_op(*_curr_code_sec, L"LBU A0, " + std::to_wstring(data_read_size + 3) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
				add_op(*_curr_code_sec, L"LBU T2, " + std::to_wstring(data_read_size + 2) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"OR A0, A0, T2", false);
				add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
				add_op(*_curr_code_sec, L"LBU T2, " + std::to_wstring(data_read_size + 1) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"OR A0, A0, T2", false);
				add_op(*_curr_code_sec, L"SLLI A0, A0, 8", false);
				add_op(*_curr_code_sec, L"LBU T2, " + std::to_wstring(data_read_size) + L"(" + _S0_reg + L")", false);
				add_op(*_curr_code_sec, L"OR " + reg + L", A0, T2", false);

				data_read_size += 4;
			}

			// store value
			auto err = rv32_store(cmd.args[1], reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			// restore data pointer register if necessary
			if(cmd.args[1].size() != 1)
			{
				add_op(*_curr_code_sec, L"LW " + _S0_reg + L", " + name_space + L"__DAT_PTR", false);
			}
		}

		add_op(*_curr_code_sec, L"ADDI " + _S0_reg + L", " + _S0_reg + L", " + std::to_wstring(data_read_size), false);
		add_op(*_curr_code_sec, L"SW " + _S0_reg + L", " + name_space + L"__DAT_PTR", false);

		_req_symbols.insert(name_space + L"__DAT_PTR");
		update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);
		update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);
	}

	return C1_T_ERROR::C1_RES_OK;
}

std::wstring C1RV32Compiler::ROM_string_representation(int32_t str_len, const std::wstring &str) const
{
	return L"DB 0, " + Utils::str_tohex32(str_len) + L", " + str;
}


C1_T_ERROR C1RV32Compiler::write_code_sec(bool code_init)
{
	// code
	_stack_sub = false;
	_stack.clear();
	_stack_offset.clear();
	_ret_indexes.clear();
	_stk_alloc_op_index = _curr_code_sec->size();

	_curr_udef_str_arg_indexes.clear();

	_cmp_active = false;
	_retval_active = false;

	_clear_locals.clear();

	_allocated_arrays.clear();

	_comment.clear();

	_int_handler = false;

	bool omit_zero_init = code_init;


	for(auto ci = begin(); ci != end(); ci++)
	{
		const auto &cmd = *ci;

		for(auto si = _store_at.cbegin(); si != _store_at.cend(); si++)
		{
			if(std::get<0>(*si) == ci)
			{
				_curr_src_file_id = std::get<2>(*si);
				_curr_line_cnt = std::get<3>(*si);

				auto err = rv32_store(std::get<1>(*si), _S0_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				_store_at.erase(si);

				_cmp_active = false;
				_retval_active = false;

				break;
			}
		}

		_curr_src_file_id = cmd.src_file_id;
		_curr_line_cnt = cmd.line_cnt;

		if(B1CUtils::is_label(cmd))
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			add_lbl(*_curr_code_sec, _curr_code_sec->cend(), cmd.cmd, false);
			// labels are processed in load_next_command() function
			//_all_symbols.insert(cmd.cmd);

			const auto ufn = _ufns.find(cmd.cmd);

			if(ufn != _ufns.cend() || _sub_entry_labels.find(cmd.cmd) != _sub_entry_labels.cend())
			{
				auto err = rv32_init_stack(true);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			// collect STRING argument indexes of a function declared with DEF (to release the strings when leaving the function)
			if(ufn != _ufns.cend())
			{
				_curr_udef_str_arg_indexes.clear();

				for(auto a = 0; a < ufn->second.args.size(); a++)
				{
					if(ufn->second.args[a].type == B1Types::B1T_STRING)
					{
						_curr_udef_str_arg_indexes.push_back(a);
					}
				}
			}

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.clear();

			omit_zero_init = false;

			continue;
		}

		if(B1CUtils::is_inline_asm(cmd))
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto err = write_inline_asm_cmd(cmd);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.clear();

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"NS")
		{
			if(cmd.args[0][0].value.empty())
			{
				return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
			}

			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			_curr_name_space = cmd.args[0][0].value;
			_next_label = 32768;
			_next_local = 32768;

			continue;
		}

		if(cmd.cmd == L"GA")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			const auto &var = _vars.find(cmd.args[0][0].value)->second;

			if(cmd.args.size() == 2)
			{
				// omit initialization of scalar non-volatile variables in .CODE INIT section
				if(!omit_zero_init)
				{
					auto err = rv32_st_gf(var, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
			}
			else
			{
				// allocate array memory
				auto err = rv32_st_ga(cmd, var);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				_allocated_arrays.insert(cmd.args[0][0].value);
			}

			_cmp_active = false;
			_retval_active = false;

			continue;
		}

		if(cmd.cmd == L"GF")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			const auto var = _vars.find(cmd.args[0][0].value);
			
			auto err = (var != _vars.end()) ?
				rv32_st_gf(var->second, false) :
				rv32_st_gf(_mem_areas.find(cmd.args[0][0].value)->second, true);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.erase(cmd.args[0][0].value);

			continue;
		}

		if(cmd.cmd == L"GET")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto in_dev = _global_settings.GetIoDeviceName(cmd.args[0][0].value);

			if(in_dev.empty())
			{
				if(cmd.args[0][0].value.empty())
				{
					return C1_T_ERROR::C1_RES_ENODEFIODEV;
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKIODEV;
				}
			}

			auto dev_opts = _global_settings.GetDeviceOptions(in_dev);
			if(dev_opts == nullptr || dev_opts->find(B1C_DEV_OPT_BIN) == dev_opts->cend())
			{
				return C1_T_ERROR::C1_RES_EWDEVTYPE;
			}

			std::wstring suffix =	(cmd.args[1][0].type == B1Types::B1T_BYTE)	? L"_B" :
									(cmd.args[1][0].type == B1Types::B1T_INT)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_WORD)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_LONG)	? L"_L" : L"";

			bool arr_range = false;

			if(cmd.args.size() != 2)
			{
				suffix = L"_A";

				// load starting address in A1, data size A2
				auto err = rv32_load_ptr(cmd.args[1], cmd.args[2]);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				arr_range = true;
			}

			if(dev_opts->find(B1C_DEV_OPT_INL) == dev_opts->cend())
			{
				std::wstring res_reg = L"A0";

				if(!arr_range && cmd.args[1].size() != 1)
				{
					RV32_USES_REG(_S0_reg);

					res_reg = _S0_reg;
				}

				RV32_USES_REG(L"RA");
				add_call_op(L"__LIB_" + in_dev + L"_GET" + suffix);

				if(!arr_range)
				{
					if(cmd.args[1].size() != 1)
					{
						add_op(*_curr_code_sec, L"MV " + _S0_reg + L", A0", false);
					}

					auto err = rv32_store(cmd.args[1], res_reg);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
			}
			else
			{
				// inline code
				auto saved_it = ci++;

				if(!arr_range)
				{
					// deferred store operaton
					RV32_USES_REG(_S0_reg);
					_store_at.emplace_back(std::make_tuple(ci, cmd.args[1], _curr_src_file_id, _curr_line_cnt));
				}

				auto err = load_inline(0, L"__LIB_" + in_dev + L"_GET" + suffix + L"_INL", ci);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				ci = saved_it;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"CALL")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			if(cmd.args.size() > 1)
			{
				B1_CMP_ARG fnarg;

				fnarg.emplace_back(cmd.args[0][0].value);
				for(auto a = cmd.args.begin() + 1; a != cmd.args.end(); a++)
				{
					if(a->size() != 1)
					{
						return C1_T_ERROR::C1_RES_ENOTIMP;
					}
					fnarg.emplace_back((*a)[0]);
				}

				auto fn = get_fn(fnarg);
				if(fn == nullptr)
				{
					return static_cast<C1_T_ERROR>(B1_RES_EUNKIDENT);
				}

				if(fn->rettype != B1Types::B1T_NONE)
				{
					_warnings.push_back(std::make_tuple(GetCurrLineNum(), GetCurrFileName(), C1_T_WARNING::C1_WRN_WFNRVALIGN));
				}

				auto err = rv32_load_fn_args(fn, fnarg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			RV32_USES_REG(L"RA");

			add_call_op(cmd.args[0][0].value);

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.clear();

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"LA")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			// get local size
			int32_t size1;
			if(!B1CUtils::get_asm_type(cmd.args[1][0].type, nullptr, &size1))
			{
				return C1_T_ERROR::C1_RES_EINVTYPNAME;
			}

			auto local = B1_TYPED_VALUE(cmd.args[0][0].value, cmd.args[1][0].type);

			if(_cmp_active)
			{
				if(cmd.args[1][0].type == B1Types::B1T_STRING)
				{
					// string local variable must be emptied right after creation
					auto err = rv32_local_alloc(local, true);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					_clear_locals.insert(cmd.args[0][0].value);
				}
				else
				{
					auto err = rv32_local_alloc(local, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
			}
			else
			{
				if(cmd.args[1][0].type == B1Types::B1T_STRING)
				{
					// string local variable must be emptied right after creation
					auto err = rv32_local_alloc(local, true);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					_clear_locals.insert(cmd.args[0][0].value);
				}
				else
				{
					auto err = rv32_local_alloc(local, false);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
			}

			_retval_active = false;

			continue;
		}

		if(cmd.cmd == L"LF")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			const auto &loc_name = cmd.args[0][0].value;
			int32_t loc_off = _stack_offset.find(loc_name)->second;
			const auto &local = _stack[loc_off];

			bool not_used = (_clear_locals.find(loc_name) != _clear_locals.cend());

			if(_cmp_active)
			{
				if(local.first.type == B1Types::B1T_STRING && !not_used)
				{
					RV32_USES_REG(L"A1");
					RV32_USES_REG(L"RA");

					C1_T_ERROR err;

					std::wstring reg1id;
					if(_cmp_reg1 != _S0_reg)
					{
						err = rv32_push_reg(_cmp_reg1, reg1id);
						if(err != C1_T_ERROR::C1_RES_OK)
						{
							return err;
						}
					}

					std::wstring reg2id;
					if(_cmp_type != B1Types::B1T_STRING)
					{
						err = rv32_push_reg(_cmp_reg2, reg2id);
						if(err != C1_T_ERROR::C1_RES_OK)
						{
							return err;
						}
					}

					// A0 register is used by string comparison, A0 and T1/S0 registers are used when comparing numeric values
					err = rv32_local_free(loc_name, L"A1");
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					add_call_op(L"__LIB_STR_RLS");

					if(_cmp_type != B1Types::B1T_STRING)
					{
						err = rv32_pop_reg(reg2id, _cmp_reg2);
						if(err != C1_T_ERROR::C1_RES_OK)
						{
							return err;
						}
					}
					
					if(_cmp_reg1 != _S0_reg)
					{
						err = rv32_pop_reg(reg1id, _cmp_reg1);
						if(err != C1_T_ERROR::C1_RES_OK)
						{
							return err;
						}
					}
				}
				else
				{
					rv32_local_free(loc_name);
				}
			}
			else
			if(_retval_active)
			{
				// after RETVAL command LF should not change A0 register (to preserve function return value)
				if(local.first.type == B1Types::B1T_STRING && !not_used)
				{
					RV32_USES_REG(L"A1");
					RV32_USES_REG(L"RA");

					auto err = rv32_local_free(loc_name, L"A1");
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					std::wstring A0id;
					err = rv32_push_reg(L"A0", A0id);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					add_call_op(L"__LIB_STR_RLS");

					err = rv32_pop_reg(A0id, L"A0");
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				{
					rv32_local_free(loc_name);
				}
			}
			else
			{
				if(local.first.type == B1Types::B1T_STRING && !not_used)
				{
					RV32_USES_REG(L"A1");
					RV32_USES_REG(L"RA");

					auto err = rv32_local_free(loc_name, L"A1");
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}

					add_call_op(L"__LIB_STR_RLS");
				}
				else
				{
					rv32_local_free(loc_name);
				}
			}

			_clear_locals.erase(cmd.args[0][0].value);

			continue;
		}

		if(cmd.cmd == L"MA")
		{
			continue;
		}

		if(cmd.cmd == L"DAT")
		{
			continue;
		}

		if(cmd.cmd == L"DEF")
		{
			continue;
		}

		if(cmd.cmd == L"IN")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto in_dev = _global_settings.GetIoDeviceName(cmd.args[0][0].value);

			if(in_dev.empty())
			{
				if(cmd.args[0][0].value.empty())
				{
					return C1_T_ERROR::C1_RES_ENODEFIODEV;
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKIODEV;
				}
			}

			auto dev_opts = _global_settings.GetDeviceOptions(in_dev);
			if(dev_opts == nullptr || dev_opts->find(B1C_DEV_OPT_TXT) == dev_opts->cend())
			{
				return C1_T_ERROR::C1_RES_EWDEVTYPE;
			}

			std::wstring res_reg = L"A0";

			if(cmd.args[1].size() != 1)
			{
				RV32_USES_REG(_S0_reg);

				res_reg = _S0_reg;
			}

			RV32_USES_REG(L"RA");

			add_call_op(L"__LIB_" + in_dev + L"_IN");

			if(cmd.args[1][0].type != B1Types::B1T_STRING)
			{
				RV32_USES_REG(L"A1");

				add_op(*_curr_code_sec, L"MV A1, A0", false);

				if(cmd.args[1][0].type == B1Types::B1T_BYTE)
				{
					add_call_op(L"__LIB_STR_CBYTE");
				}
				else
				if(cmd.args[1][0].type == B1Types::B1T_INT)
				{
					add_call_op(L"__LIB_STR_CINT");
				}
				else
				if(cmd.args[1][0].type == B1Types::B1T_WORD)
				{
					add_call_op(L"__LIB_STR_CWRD");
				}
				else
				if(cmd.args[1][0].type == B1Types::B1T_LONG)
				{
					add_call_op(L"__LIB_STR_VAL");
				}
			}

			if(cmd.args[1].size() != 1)
			{
				add_op(*_curr_code_sec, L"MV " + _S0_reg + L", A0", false);
			}

			// store value
			auto err = rv32_store(cmd.args[1], res_reg);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"IOCTL")
		{
			auto err = rv32_write_ioctl(ci);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"OUT")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto out_dev = _global_settings.GetIoDeviceName(cmd.args[0][0].value);

			if(out_dev.empty())
			{
				if(cmd.args[0][0].value.empty())
				{
					return C1_T_ERROR::C1_RES_ENODEFIODEV;
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKIODEV;
				}
			}

			auto dev_opts = _global_settings.GetDeviceOptions(out_dev);
			if(dev_opts == nullptr || dev_opts->find(B1C_DEV_OPT_TXT) == dev_opts->cend())
			{
				return C1_T_ERROR::C1_RES_EWDEVTYPE;
			}

			if(cmd.args[1][0].value == L"NL")
			{
				RV32_USES_REG(L"RA");

				// print new line
				add_call_op(L"__LIB_" + out_dev + L"_NL");
			}
			else
			if(cmd.args[1][0].value == L"TAB")
			{
				RV32_USES_REG(L"A1");
				RV32_USES_REG(L"RA");

				// PRINT TAB(n) function
				// TAB(0) is a special case: move to the next print zone
				// load argument of TAB or SPC function
				std::wstring arg_reg = L"A1";
				auto err = rv32_load(cmd.args[1][1], B1Types::B1T_BYTE, LVT::LVT_REG, arg_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
				add_call_op(L"__LIB_" + out_dev + L"_TAB");
			}
			else
			if(cmd.args[1][0].value == L"SPC")
			{
				RV32_USES_REG(L"A1");
				RV32_USES_REG(L"RA");

				// PRINT SPC(n) function
				// load argument of TAB or SPC function
				std::wstring arg_reg = L"A1";
				auto err = rv32_load(cmd.args[1][1], B1Types::B1T_BYTE, LVT::LVT_REG, arg_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
				add_call_op(L"__LIB_" + out_dev + L"_SPC");
			}
			else
			{
				RV32_USES_REG(L"A1");
				RV32_USES_REG(L"RA");

				std::wstring arg_reg = L"A1";

				if(cmd.args[1][0].type == B1Types::B1T_STRING)
				{
					auto err = rv32_load(cmd.args[1], B1Types::B1T_STRING, LVT::LVT_REG, arg_reg);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
				else
				{
					auto err = rv32_load(cmd.args[1], cmd.args[1][0].type, LVT::LVT_REG, arg_reg);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
					add_call_op(L"__LIB_STR_STR");

					add_op(*_curr_code_sec, L"MV A1, A0", false);
				}

				add_call_op(L"__LIB_" + out_dev + L"_OUT");
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"PUT")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto out_dev = _global_settings.GetIoDeviceName(cmd.args[0][0].value);

			if(out_dev.empty())
			{
				if(cmd.args[0][0].value.empty())
				{
					return C1_T_ERROR::C1_RES_ENODEFIODEV;
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKIODEV;
				}
			}

			auto dev_opts = _global_settings.GetDeviceOptions(out_dev);
			if(dev_opts == nullptr || dev_opts->find(B1C_DEV_OPT_BIN) == dev_opts->cend())
			{
				return C1_T_ERROR::C1_RES_EWDEVTYPE;
			}

			std::wstring suffix =	(cmd.args[1][0].type == B1Types::B1T_BYTE)	? L"_B" :
									(cmd.args[1][0].type == B1Types::B1T_INT)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_WORD)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_LONG)	? L"_L" :
									(cmd.args[1][0].type == B1Types::B1T_STRING)? L"_S" : L"";

			if(cmd.args.size() == 2)
			{
				// A0 in case of inline code, A1 in case of function call
				std::wstring reg = L"A0";

				if(dev_opts->find(B1C_DEV_OPT_INL) == dev_opts->cend())
				{
					RV32_USES_REG(L"A1");
					reg = L"A1";
				}

				auto err = rv32_load(cmd.args[1], cmd.args[1][0].type, LVT::LVT_REG, reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			{
				suffix = L"_A";

				// load starting address in A1, data size A2
				auto err = rv32_load_ptr(cmd.args[1], cmd.args[2]);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			if(dev_opts->find(B1C_DEV_OPT_INL) == dev_opts->cend())
			{
				RV32_USES_REG(L"RA");
				add_call_op(L"__LIB_" + out_dev + L"_PUT" + suffix);
			}
			else
			{
				// inline code
				auto saved_it = ci++;

				auto err = load_inline(0, L"__LIB_" + out_dev + L"_PUT" + suffix + L"_INL", ci);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				ci = saved_it;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"RST")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			std::wstring name_space = cmd.args[0][0].value;

			if(_data_stmts.find(name_space) == _data_stmts.end())
			{
				return C1_T_ERROR::C1_RES_ENODATA;
			}

			name_space = name_space.empty() ? std::wstring() : (name_space + L"::");

			if(cmd.args.size() == 1)
			{
				add_op(*_curr_code_sec, L"LA A0, " + name_space + L"__DAT_START", false);
				_req_symbols.insert(name_space + L"__DAT_START");
			}
			else
			{
				auto rst_label = _dat_rst_labels.find(cmd.args[1][0].value);
				if(rst_label == _dat_rst_labels.end())
				{
					return C1_T_ERROR::C1_RES_EUNRESSYMBOL;
				}
				add_op(*_curr_code_sec, L"LA A0, " + rst_label->second, false);
			}

			add_op(*_curr_code_sec, L"SW A0, " + name_space + L"__DAT_PTR", false);
			_req_symbols.insert(name_space + L"__DAT_PTR");
			update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);

			_cmp_active = false;
			_retval_active = false;

			continue;
		}

		if(cmd.cmd == L"READ")
		{
			auto err = rv32_write_read(ci);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"RETVAL")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			std::wstring ret_reg = L"A0";

			if(cmd.args[0].size() == 1 && cmd.args[0][0].type == B1Types::B1T_STRING && cmd.args[1][0].type == B1Types::B1T_STRING && _locals.find(cmd.args[0][0].value) != _locals.cend())
			{
				// do not call __LIB_STR_CPY for the local
				auto err = rv32_load(cmd.args[0][0], cmd.args[1][0].type, LVT::LVT_REG, ret_reg, nullptr, nullptr, false);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
				// do not call __LIB_STR_RLS for the local
				_clear_locals.insert(cmd.args[0][0].value);
			}
			else
			{
				auto err = rv32_load(cmd.args[0], cmd.args[1][0].type, LVT::LVT_REG, ret_reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			_cmp_active = false;
			_retval_active = true;
			_retval_type = cmd.args[1][0].type;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"RET")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			_ret_indexes.push_back((int32_t)_curr_code_sec->size());

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.clear();

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"SET")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			if(cmd.args[0][0].value == L"ERR")
			{
				if(!B1CUtils::is_num_val(cmd.args[1][0].value))
				{
					return static_cast<C1_T_ERROR>(B1_RES_ETYPMISM);
				}

				int32_t n;
				auto err = Utils::str2int32(cmd.args[1][0].value, n);
				if(err != B1_RES_OK)
				{
					return static_cast<C1_T_ERROR>(err);
				}

				if(n == 0)
				{
					add_op(*_curr_code_sec, L"SB ZERO, __LIB_ERR_LAST_ERR", false);
				}
				else
				{
					add_op(*_curr_code_sec, L"LI A0, " + std::to_wstring(n), false);
					add_op(*_curr_code_sec, L"SB A0, __LIB_ERR_LAST_ERR", false);
				}
				_init_files.push_back(L"__LIB_ERR_LAST_ERR");
				_req_symbols.insert(L"__LIB_ERR_LAST_ERR");
			}

			_cmp_active = false;
			_retval_active = false;

			continue;
		}

		if(cmd.cmd == L"TRR")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto trr_dev = _global_settings.GetIoDeviceName(cmd.args[0][0].value);

			if(trr_dev.empty())
			{
				if(cmd.args[0][0].value.empty())
				{
					return C1_T_ERROR::C1_RES_ENODEFIODEV;
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKIODEV;
				}
			}

			auto dev_opts = _global_settings.GetDeviceOptions(trr_dev);
			if(dev_opts == nullptr || dev_opts->find(B1C_DEV_OPT_BIN) == dev_opts->cend())
			{
				return C1_T_ERROR::C1_RES_EWDEVTYPE;
			}

			std::wstring suffix =	(cmd.args[1][0].type == B1Types::B1T_BYTE)	? L"_B" :
									(cmd.args[1][0].type == B1Types::B1T_INT)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_WORD)	? L"_W" :
									(cmd.args[1][0].type == B1Types::B1T_LONG)	? L"_L" : L"";

			bool arr_range = false;

			if(cmd.args.size() == 2)
			{
				// A0 in case of inline code, A1 in case of function call
				std::wstring reg = L"A0";

				if(dev_opts->find(B1C_DEV_OPT_INL) == dev_opts->cend())
				{
					RV32_USES_REG(L"A1");
					reg = L"A1";
				}

				auto err = rv32_load(cmd.args[1], cmd.args[1][0].type, LVT::LVT_REG, reg);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			{
				suffix = L"_A";

				// load starting address in A1, data size A2
				auto err = rv32_load_ptr(cmd.args[1], cmd.args[2]);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				arr_range = true;
			}

			if(dev_opts->find(B1C_DEV_OPT_INL) == dev_opts->cend())
			{
				std::wstring res_reg = L"A0";

				if(!arr_range && cmd.args[1].size() != 1)
				{
					RV32_USES_REG(_S0_reg);

					res_reg = _S0_reg;
				}

				RV32_USES_REG(L"RA");
				add_call_op(L"__LIB_" + trr_dev + L"_TRR" + suffix);

				if(!arr_range)
				{
					if(cmd.args[1].size() != 1)
					{
						add_op(*_curr_code_sec, L"MV " + _S0_reg + L", A0", false);
					}

					auto err = rv32_store(cmd.args[1], res_reg);
					if(err != C1_T_ERROR::C1_RES_OK)
					{
						return err;
					}
				}
			}
			else
			{
				// inline code
				auto saved_it = ci++;

				if(!arr_range)
				{
					// deferred store operaton
					RV32_USES_REG(_S0_reg);
					_store_at.emplace_back(std::make_tuple(ci, cmd.args[1], _curr_src_file_id, _curr_line_cnt));
				}

				auto err = load_inline(0, L"__LIB_" + trr_dev + L"_TRR" + suffix + L"_INL", ci);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}

				ci = saved_it;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"END")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto err = rv32_init_stack(false);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_int_handler = false;

			_cmp_active = false;
			_retval_active = false;

			_allocated_arrays.clear();

			_curr_udef_str_arg_indexes.clear();

			for(const auto &epc: _end_placement)
			{
				auto err = load_inline(0, epc.second.at(L"FILE_NAME"), std::next(ci), epc.second);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			_end_placement.clear();

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"ERR")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			_init_files.push_back(L"__LIB_ERR_LAST_ERR");
			_req_symbols.insert(L"__LIB_ERR_LAST_ERR");
			if(cmd.args[0][0].value.empty())
			{
				add_op(*_curr_code_sec, L"LBU A0, __LIB_ERR_LAST_ERR", false);
				add_op(*_curr_code_sec, L"BNE A0, ZERO, " + cmd.args[1][0].value, false);
			}
			else
			{
				add_op(*_curr_code_sec, L"LBU A0, __LIB_ERR_LAST_ERR", false);
				add_op(*_curr_code_sec, L"LI T1, " + cmd.args[0][0].value, false);
				add_op(*_curr_code_sec, L"BEQ A0, T1, " + cmd.args[1][0].value, false);
			}
			_req_symbols.insert(cmd.args[1][0].value);

			_cmp_active = false;

			continue;
		}

		if(cmd.cmd == L"IMP")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto err = load_inline(0, cmd.args[0][0].value, std::next(ci));
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}


		if(cmd.cmd == L"INI")
		{
			continue;
		}

		if(cmd.cmd == L"INL")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto err = load_inline(0, cmd.args[0][0].value, std::next(ci));
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"INT")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto err = rv32_init_stack(true);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			std::string irq_name = Utils::wstr2str(cmd.args[0][0].value);
			int int_ind = _global_settings.GetInterruptIndex(irq_name);
			
			if(int_ind < 0)
			{
				// unknown interrupt name
				return C1_T_ERROR::C1_RES_EUNKINT;
			}

 			auto int_hnd = _irq_handlers.find(int_ind);
			if(int_hnd != _irq_handlers.end() && !int_hnd->second.empty())
			{
				// multiple handlers are defined for the same interrupt
				return C1_T_ERROR::C1_RES_EMULTINTHND;
			}

			const auto int_lbl_name = L"__" + cmd.args[0][0].value;

			add_lbl(*_curr_code_sec, _curr_code_sec->cend(), int_lbl_name, false);
			_all_symbols.insert(int_lbl_name);
			
			_irq_handlers[int_ind] = int_lbl_name;
			_req_symbols.insert(int_lbl_name);

			// correct stack allocation place saved with rv32_init_stack call above (because it must take place after
			// int_lbl_name label)
			_stk_alloc_op_index = _curr_code_sec->size();

			_int_handler = true;

			omit_zero_init = false;

			continue;
		}

		if(cmd.cmd == L"USES")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			auto reg = _global_regs.find(cmd.args[0][0].value);
			if(reg == _global_regs.cend())
			{
				return static_cast<C1_T_ERROR>(B1_RES_ESYNTAX);
			}

			RV32_USES_REG(reg->second);

			continue;
		}

		if(cmd.cmd == L"JMP")
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			add_op(*_curr_code_sec, L"J " + cmd.args[0][0].value, false);
			_req_symbols.insert(cmd.args[0][0].value);

			_cmp_active = false;
			_retval_active = false;

			continue;
		}

		if(cmd.cmd == L"JT" || cmd.cmd == L"JF")
		{
			if(!_cmp_active)
			{
				return C1_T_ERROR::C1_RES_ENOCMPOP;
			}

			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			if(_cmp_type == B1Types::B1T_STRING)
			{
				std::wstring op;

				if(_cmp_op == L"==")
				{
					op = (cmd.cmd == L"JT") ? L"BEQ" : L"BNE";
				}
				else
				if(_cmp_op == L"<>")
				{
					op = (cmd.cmd == L"JT") ? L"BNE" : L"BEQ";
				}
				else
				if(_cmp_op == L"<")
				{
					op = (cmd.cmd == L"JT") ? L"BLT" : L"BGE";
				}
				else
				if(_cmp_op == L">=")
				{
					op = (cmd.cmd == L"JT") ? L"BGE" : L"BLT";
				}
				else
				{
					return C1_T_ERROR::C1_RES_EUNKINST;
				}

				add_op(*_curr_code_sec, op + L" " + _cmp_reg1 + L", ZERO, " + cmd.args[0][0].value, false);
				_req_symbols.insert(cmd.args[0][0].value);
			}
			else
			{
				std::wstring op;

				if(_cmp_type == B1Types::B1T_BYTE || _cmp_type == B1Types::B1T_WORD)
				{
					if(_cmp_op == L"==")
					{
						op = (cmd.cmd == L"JT") ? L"BEQ" : L"BNE";
					}
					else
					if(_cmp_op == L"<>")
					{
						op = (cmd.cmd == L"JT") ? L"BNE" : L"BEQ";
					}
					else
					if(_cmp_op == L"<")
					{
						op = (cmd.cmd == L"JT") ? L"BLTU" : L"BGEU";
					}
					else
					if(_cmp_op == L">=")
					{
						op = (cmd.cmd == L"JT") ? L"BGEU" : L"BLTU";
					}
					else
					{
						return C1_T_ERROR::C1_RES_EUNKINST;
					}
				}
				else
				{
					if(_cmp_op == L"==")
					{
						op = (cmd.cmd == L"JT") ? L"BEQ" : L"BNE";
					}
					else
					if(_cmp_op == L"<>")
					{
						op = (cmd.cmd == L"JT") ? L"BNE" : L"BEQ";
					}
					else
					if(_cmp_op == L"<")
					{
						op = (cmd.cmd == L"JT") ? L"BLT" : L"BGE";
					}
					else
					if(_cmp_op == L">=")
					{
						op = (cmd.cmd == L"JT") ? L"BGE" : L"BLT";
					}
					else
					{
						return C1_T_ERROR::C1_RES_EUNKINST;
					}
				}

				add_op(*_curr_code_sec, op + L" " + _cmp_reg1 + L", " + _cmp_reg2 + L", " + cmd.args[0][0].value, false);
				_req_symbols.insert(cmd.args[0][0].value);
			}

			_cmp_active = false;
			_retval_active = false;

			continue;
		}

		if(B1CUtils::is_un_op(cmd))
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			// unary operation
			auto err = rv32_un_op(cmd, omit_zero_init);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				return err;
			}

			_cmp_active = false;
			_retval_active = false;

			if(cmd.cmd != L"=")
			{
				omit_zero_init = false;
			}

			continue;
		}
		
		if(B1CUtils::is_bin_op(cmd))
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			// additive operation
			if(cmd.cmd == L"+" || cmd.cmd == L"-")
			{
				auto err = rv32_add_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			// multiplicative operation
			if(cmd.cmd == L"*" || cmd.cmd == L"/" || cmd.cmd == L"%" || cmd.cmd == L"^")
			{
				auto err = rv32_mul_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			// bitwise operation
			if(cmd.cmd == L"&" || cmd.cmd == L"|" || cmd.cmd == L"~")
			{
				auto err = rv32_bit_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			// shift operation
			if(cmd.cmd == L"<<" || cmd.cmd == L">>")
			{
				auto err = rv32_shift_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			_cmp_active = false;
			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		if(B1CUtils::is_log_op(cmd))
		{
			if(_out_src_lines)
			{
				_comment = Utils::str_trim(_src_lines[cmd.src_line_id]);
			}

			if(cmd.args[0][0].type == B1Types::B1T_STRING || cmd.args[1][0].type == B1Types::B1T_STRING)
			{
				// string comparison
				auto err = rv32_str_cmp_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}
			else
			{
				// numeric comparison
				auto err = rv32_num_cmp_op(cmd);
				if(err != C1_T_ERROR::C1_RES_OK)
				{
					return err;
				}
			}

			_retval_active = false;

			omit_zero_init = false;

			continue;
		}

		return C1_T_ERROR::C1_RES_EUNKINST;
	}

	auto err = rv32_init_stack(false);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		return err;
	}

	if(!_store_at.empty() || !_end_placement.empty())
	{
		return C1_T_ERROR::C1_RES_EINTERR;
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1RV32Compiler::C1RV32Compiler(bool out_src_lines, bool opt_nocheck)
: C1Compiler(out_src_lines, opt_nocheck)
, _stack_sub(false)
, _stk_alloc_op_index(-1)
, _cmp_active(false)
, _cmp_type(B1Types::B1T_UNKNOWN)
, _retval_active(false)
, _retval_type(B1Types::B1T_UNKNOWN)
, _int_handler(false)
, _used_regs(nullptr)
{
	_call_stmt = L"CALL";
	_ret_stmt = L"RET";

	// saved register used with READ and GA (rv32_init_array) statements, to load value of the 1st operand of arithmetic operators and to preserve their results,
	// with numeric comparison operators, for GET and TRR inline statements to return their values
	_S0_reg = L"S0";
	// saved register used when calculating multi-dimensional array offsets (rv32_arr_offset) or with GA stmt when all its sizes are scalar values (rv32_init_array -> rv32_get_array_size)
	_S1_reg = L"S1";

	// temporary solution: the function names list should be filled from the MCU cfg file
	if(_global_settings.GetMultiplication())
	{
		add_alt_fn_name(L"__LIB_COM_POW", L"__LIB_COM_POW_M");
		if(_global_settings.GetDivision())
		{
			add_alt_fn_name(L"__LIB_USART1_TAB", L"__LIB_USART1_TAB_MD");
		}
		else
		{
			add_alt_fn_name(L"__LIB_USART1_TAB", L"__LIB_USART1_TAB_M");
		}
	}
	if(_global_settings.GetDivision())
	{
		add_alt_fn_name(L"__LIB_STR_STR", L"__LIB_STR_STR_D");
	}

	// create another .CODE section
	_code_secs.emplace_back();
}

C1RV32Compiler::~C1RV32Compiler()
{
}

C1_T_ERROR C1RV32Compiler::WriteCodeInitBegin()
{
	_comment.clear();

	if(!_irq_handlers.empty())
	{
		// interrupt vector table
		add_op(_code_init_sec, L"I32.J __START", false); // must be 4-byte J instruction
		_req_symbols.insert(L"__START");

		int prev = 0;

		for(const auto &i: _irq_handlers)
		{
			for(int n = prev + 1; n < i.first; n++)
			{
				add_op(_code_init_sec, L"I32.J __UNHANDLED", false);
				_req_symbols.insert(L"__UNHANDLED");
			}

			add_op(_code_init_sec, L"I32.J " + i.second, false);
			_req_symbols.insert(i.second);

			prev = i.first;
		}

		if(_req_symbols.find(L"__UNHANDLED") != _req_symbols.end())
		{
			// unhandled interrupt handler (empty loop)
			add_lbl(_code_init_sec, _code_init_sec.cend(), L"__UNHANDLED", false);
			_all_symbols.insert(L"__UNHANDLED");
			add_op(_code_init_sec, L"J __UNHANDLED", false);
		}
	}

	// init code begin
	add_lbl(_code_init_sec, _code_init_sec.cend(), L"__START", false);
	_all_symbols.insert(L"__START");

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::WriteCodeInitEnd()
{
	if(_const_size != 0)
	{
		add_op(_code_init_sec, L"J __CODE_START", false);
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::WriteDATInit()
{
	auto &csi = _code_secs.front();

	// DAT statements initialization code
	for(auto const &ns: _data_stmts_init)
	{
		std::wstring name_space = ns.empty() ? std::wstring() : (ns + L"::");

		add_op(csi, L"LA A0, " + name_space + L"__DAT_START", false);
		_req_symbols.insert(name_space + L"__DAT_START");
		add_op(csi, L"SW A0, " + name_space + L"__DAT_PTR", false);
		_req_symbols.insert(name_space + L"__DAT_PTR");
		update_vars_stats(name_space + L"__DAT_PTR", VST::VST_SIMPLE, B1Types::B1T_LONG);
	}

	return C1_T_ERROR::C1_RES_OK;
}

C1_T_ERROR C1RV32Compiler::Optimize1(bool &changed)
{
	auto &cs = *std::next(_code_secs.begin());
	auto i = cs.begin();

	while(i != cs.end())
	{
		int32_t rule_id = 0x10000;

		auto &ao = *static_cast<B1_ASM_OP_RV32 *>(i->get());

		if(ao._type == AOT::AOT_LABEL)
		{
			_opt_labels[ao._data] = i;
			i++;
			continue;
		}

		if(ao._is_inline || !ao.Parse())
		{
			i++;
			continue;
		}


		auto next1 = std::next(i);
		if(next1 == cs.end())
		{
			i++;
			continue;
		}

		auto &aon1 = *static_cast<B1_ASM_OP_RV32 *>(next1->get());
		if(aon1._is_inline || !aon1.Parse())
		{
			i++;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if(!ao._volatile && !aon1._volatile && ao._op == L"SW" && aon1._op == L"LW" && ao._args == aon1._args)
		{
			// SW A0, 0(SP)
			// -LW A0, 0(SP)
			del_op(cs, next1);

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if(
			(ao._op == L"LI" || ao._op == L"LB" || ao._op == L"LBU" || ao._op == L"LH" || ao._op == L"LHU" || ao._op == L"LW") && ao._args[0] == _S0_reg && (ao._args.size() == 2 || (ao._args.size() == 3 && ao._args[2] != L"A0")) &&
			(aon1._op == L"SB" || aon1._op == L"SH" || aon1._op == L"SW") && aon1._args[0] == _S0_reg && (aon1._args.size() == 2 || (aon1._args.size() == 3 && aon1._args[2] != L"A0"))
			)
		{
			// LI/LH/LHU/LB/LBU/LW S0, ...
			// SB/SH/SW S0, ...
			// ->
			// LI A0, ...
			// SB/SH/SW A0, ...
			ao._data = ao._op + L" A0, " + ao._args[1] + (ao._args.size() == 2 ? L"" : (L"(" + ao._args[2] + L")"));
			ao._parsed = false;
			aon1._data = aon1._op + L" A0, " + aon1._args[1] + (aon1._args.size() == 2 ? L"" : (L"(" + aon1._args[2] + L")"));
			aon1._parsed = false;

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}


		auto next2 = std::next(next1);
		if(next2 == cs.end())
		{
			i++;
			continue;
		}

		auto &aon2 = *static_cast<B1_ASM_OP_RV32 *>(next2->get());
		if(aon2._is_inline || !aon2.Parse())
		{
			i++;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if (
			ao._op == L"CALL" &&
			aon1._op == L"MV" && aon1._args[0] == _S0_reg && aon1._args[1] == L"A0" &&
			(aon2._op == L"SB" || aon2._op == L"SH" || aon2._op == L"SW") && aon2._args[0] == _S0_reg
			)
		{
			// CALL ...
			// MV S0, A0
			// SB/SH/SW S0, ...
			// ->
			// CALL ...
			// SB/SH/SW A0, ...
			aon2._data = aon2._op + L" A0, " + aon2._args[1] + (aon2._args.size() == 2 ? L"" : (L"(" + aon2._args[2] + L")"));
			aon2._parsed = false;
			del_op(cs, next1);

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if (
			(ao._op == L"LB" || ao._op == L"LBU" || ao._op == L"LH" || ao._op == L"LHU" || ao._op == L"LW") && ao._args[0] == _S0_reg &&
			aon1._op == L"MV" && aon1._args[0] == L"A1" && aon1._args[1] == _S0_reg &&
			aon2._op == L"CALL"
			)
		{
			// LB/LBU/LH/LHU/LW S0, ...
			// MV A1, S0
			// CALL ...
			// ->
			// LB/LBU/LH/LHU/LW A1, ...
			// CALL ...
			ao._data = ao._op + L" A1, " + ao._args[1] + (ao._args.size() == 2 ? L"" : (L"(" + ao._args[2] + L")"));
			aon2._parsed = false;
			del_op(cs, next1);

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}


		auto next3 = std::next(next2);
		if(next3 == cs.end())
		{
			i++;
			continue;
		}

		auto &aon3 = *static_cast<B1_ASM_OP_RV32 *>(next3->get());
		if(aon3._is_inline || !aon3.Parse())
		{
			i++;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if(
			((ao._op == L"LA" && ao._args[0] == _S0_reg) || (ao._op == L"MV" && ao._args[0] == _S0_reg && ao._args[1] == L"A0")) &&
			aon1._op == L"LW" && aon1._args[0] == L"A1" && (aon1._args.size() == 2 || (aon1._args.size() == 3 && aon1._args[2] != L"A0")) &&
			aon2._op == L"SW" && aon2._args[0] == _S0_reg && (aon2._args.size() == 2 || (aon2._args.size() == 3 && aon2._args[2] != L"A0")) &&
			aon3._op == L"CALL" && aon3._args[0] == L"__LIB_STR_RLS"
			)
		{
			// LA S0, ...
			// LW A1, smth
			// SW S0, smth
			// CALL __LIB_STR_RLS
			// ->
			// LA A0, ...
			// LW A1, smth
			// SW A0, smth
			// CALL __LIB_STR_RLS
			// or
			// MV S0, A0
			// LW A1, smth
			// SW S0, smth
			// CALL __LIB_STR_RLS
			// ->
			// LW A1, smth
			// SW A0, smth
			// CALL __LIB_STR_RLS
			aon2._data = L"SW A0, " + aon2._args[1] + (aon2._args.size() == 2 ? L"" : (L"(" + aon2._args[2] + L")"));
			aon2._parsed = false;
			if(ao._op == L"LA")
			{
				ao._data = L"LA A0, " + ao._args[1];
				ao._parsed = false;
			}
			else
			{
				i = del_op(cs, i);
			}

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}

		auto next4 = std::next(next3);
		if(next4 == cs.end())
		{
			i++;
			continue;
		}

		auto &aon4 = *static_cast<B1_ASM_OP_RV32 *>(next4->get());
		if(aon4._is_inline || !aon4.Parse())
		{
			i++;
			continue;
		}

		auto next5 = std::next(next4);
		if(next5 == cs.end())
		{
			i++;
			continue;
		}

		auto &aon5 = *static_cast<B1_ASM_OP_RV32 *>(next5->get());
		if(aon5._is_inline || !aon5.Parse())
		{
			i++;
			continue;
		}

		rule_id++;
		update_opt_rule_usage_stat(rule_id, true);
		if(
			ao._op == L"LI" && ao._args[0] == L"A0" &&
			aon1._op == L"SW" && aon1._args[0] == L"A0" &&
			aon2._op == L"LI" && aon2._args[0] == L"A1" &&
			aon3._op == L"LW" && aon3._args == aon1._args &&
			aon4._op == L"SUB" && aon4._args[0] == L"A1" && aon4._args[1] == L"A1" && aon4._args[2] == L"A0" &&
			aon5._op == L"ADDI" && aon5._args[0] == L"A1" && aon5._args[1] == L"A1" && (aon5._args[2] == L"1" || aon5._args[2] == L"0x1" || aon5._args[2] == L"0X1")
			)
		{
			// LI A0, N1
			// SW A0, smth
			// LI A1, N2
			// LW A0, smth
			// SUB A1, A1, A0
			// ADDI A1, A1, 1
			// ->
			// SW ZERO, smth
			// LI A1, N2 + 1
			// or
			// LI A0, N1
			// SW A0, smth
			// LI A1, N2 - N1 + 1
			if(ao._args[1] == L"0" || ao._args[1] == L"0x0" || ao._args[1] == L"0X0")
			{
				ao._data = L"SW ZERO, " + aon1._args[1] + (aon1._args.size() == 2 ? L"" : (L"(" + aon1._args[2] + L")"));
				ao._parsed = false;
				aon1._data = L"LI A1, " + aon2._args[1] + L" + 1";
				aon1._parsed = false;
				del_op(cs, next2);
			}
			else
			{
				aon2._data = L"LI A1, " + aon2._args[1] + L" - " + ao._args[1] + L" + 1";
				aon2._parsed = false;
			}

			del_op(cs, next3);
			del_op(cs, next4);
			del_op(cs, next5);

			update_opt_rule_usage_stat(rule_id);
			changed = true;
			continue;
		}

		i++;
	}

	return C1_T_ERROR::C1_RES_OK;
}


static void c1rv32_print_version(FILE *fstr)
{
	std::fputs("BASIC1 RISC-V 32-bit compiler\n", fstr);
	std::fputs("MIT license\n", fstr);
	std::fputs("Version: ", fstr);
	std::fputs(version, fstr);
#ifdef B1_GIT_REVISION
	std::fputs(" (", fstr);
	std::fputs(B1_GIT_REVISION, fstr);
	std::fputs(")", fstr);
#endif
	std::fputs("\n", fstr);
}

static void c1_print_warnings(const std::vector<std::tuple<int32_t, std::string, C1_T_WARNING>> &wrns)
{
	for(auto &w: wrns)
	{
		c1_print_warning(std::get<2>(w), std::get<0>(w), std::get<1>(w), _global_settings.GetPrintWarningDesc());
	}
}

static int optimize(C1RV32Compiler &c1rv32, const std::string &opt_log_file_name, bool print_err_desc)
{
	int retcode = 0;

	if(!opt_log_file_name.empty())
	{
		auto err = c1rv32.ReadOptLogFile(opt_log_file_name);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, -1, "", print_err_desc);
			retcode = 14;
			return retcode;
		}
	}

	bool changed = true;

	while(changed)
	{
		changed = false;

		bool changed1 = true;
		while(changed1)
		{
			changed1 = false;

			auto err = c1rv32.Optimize1(changed1);
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				c1_print_warnings(c1rv32.GetWarnings());
				c1_print_error(err, -1, "", print_err_desc);
				retcode = 15;
				return retcode;
			}
			if(changed1)
			{
				changed = true;
			}
		}

		// ...
	}

	if(!opt_log_file_name.empty())
	{
		auto err = c1rv32.WriteOptLogFile(opt_log_file_name);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, -1, "", print_err_desc);
			retcode = 25;
			return retcode;
		}
	}

	return retcode;
}

int main(int argc, char** argv)
{
	int i;
	int retcode = 0;
	bool print_err_desc = false;
	bool print_version = false;
	bool out_src_lines = false;
	bool no_asm = false;
	bool no_opt = false;
	std::string ofn;
	bool args_error = false;
	std::string args_error_txt;
	std::string lib_dir;
	std::string MCU_name;
	int32_t stack_size = -1;
	int32_t heap_size = -1;
	// combination of I | E, C
	std::string extensions = "IC";
	bool opt_nocheck = false;
	std::string opt_log_file_name;
	std::string args;


	// use current locale
	std::setlocale(LC_ALL, "");


	// options
	for(i = 1; i < argc; i++)
	{
		// print error description
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'D' || argv[i][1] == 'd') &&
			argv[i][2] == 0)
		{
			print_err_desc = true;
			args = args + " -d";

			continue;
		}

		// fix stack pointer on RET statement (possible non-released local variables)
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'F' || argv[i][1] == 'f') &&
			(argv[i][2] == 'R' || argv[i][2] == 'r') &&
			argv[i][3] == 0)
		{
			_global_settings.SetFixRetStackPtr();
			continue;
		}

		// MCU extensions
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'E' || argv[i][1] == 'e') &&
			(argv[i][2] == 'X' || argv[i][2] == 'x') &&
			argv[i][3] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing MCU extensions";
			}
			else
			{
				i++;
				extensions = Utils::str_toupper(argv[i]);
			}

			continue;
		}

		// specify heap size
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'H' || argv[i][1] == 'h') &&
			(argv[i][2] == 'S' || argv[i][2] == 's') &&
			argv[i][3] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing heap size";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong heap size";
				}
				heap_size = n;
			}

			continue;
		}

		// libraries directory
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'L' || argv[i][1] == 'l') &&
			argv[i][2] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing libraries directory";
			}
			else
			{
				i++;
				lib_dir = argv[i];
				args = args + " -l " + argv[i];
			}

			continue;
		}

		// read MCU settings
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'M' || argv[i][1] == 'm') &&
			argv[i][2] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing MCU name";
			}
			else
			{
				i++;
				MCU_name = get_MCU_config_name(argv[i]);
				args = args + " -m " + MCU_name;
			}

			continue;
		}

		// print memory usage
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'M' || argv[i][1] == 'm') &&
			(argv[i][2] == 'U' || argv[i][2] == 'u') &&
			argv[i][3] == 0)
		{
			args = args + " -mu";
			continue;
		}

		// don't call assembler
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'N' || argv[i][1] == 'n') &&
			(argv[i][2] == 'A' || argv[i][2] == 'a') &&
			argv[i][3] == 0)
		{
			no_asm = true;
			continue;
		}

		// assembler option, just pass it further
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'N' || argv[i][1] == 'n') &&
			(argv[i][2] == 'C' || argv[i][2] == 'c') &&
			(argv[i][3] == 'I' || argv[i][3] == 'i') &&
			argv[i][4] == 0)
		{
			args = args + " -nci";
			continue;
		}

		// disable optimizations
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'N' || argv[i][1] == 'n') &&
			(argv[i][2] == 'O' || argv[i][2] == 'o') &&
			argv[i][3] == 0)
		{
			no_opt = true;;
			continue;
		}

		// specify output file name
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'O' || argv[i][1] == 'o') &&
			argv[i][2] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing output file name";
			}
			else
			{
				i++;
				ofn = argv[i];
			}

			continue;
		}

		// specify optimizer log file
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'O' || argv[i][1] == 'o') &&
			(argv[i][2] == 'L' || argv[i][2] == 'l') &&
			argv[i][3] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing optimizer log file name";
			}
			else
			{
				i++;
				opt_log_file_name = argv[i];
			}

			continue;
		}

		// options
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'O' || argv[i][1] == 'o') &&
			(argv[i][2] == 'P' || argv[i][2] == 'p') &&
			argv[i][3] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing option";
			}
			else
			{
				i++;
				auto opt = Utils::str_toupper(argv[i]);
				if(opt == "EXPLICIT")
				{
					b1_opt_explicit_val = 1;
				}
				else
				if(opt == "BASE1")
				{
					b1_opt_base_val = 1;
				}
				else
				if(opt == "NOCHECK")
				{
					opt_nocheck = true;
				}
				else
				{
					args_error = true;
					args_error_txt = "unknown option";
				}
			}

			continue;
		}

		// specify RAM size
		if((argv[i][0] == '-' || argv[i][0] == '/') && Utils::str_toupper(std::string(argv[i] + 1)) == "RAM_SIZE")
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing RAM size";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong RAM size";
				}
				_global_settings.SetRAMSize(n);
				args = args + " -ram_size " + argv[i];
			}

			continue;
		}

		// specify RAM starting address
		if((argv[i][0] == '-' || argv[i][0] == '/') && Utils::str_toupper(std::string(argv[i] + 1)) == "RAM_START")
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing RAM starting address";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong RAM starting address";
				}
				_global_settings.SetRAMStart(n);
				args = args + " -ram_start " + argv[i];
			}

			continue;
		}

		// specify ROM size
		if((argv[i][0] == '-' || argv[i][0] == '/') && Utils::str_toupper(std::string(argv[i] + 1)) == "ROM_SIZE")
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing ROM size";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong ROM size";
				}
				_global_settings.SetROMSize(n);
				args = args + " -rom_size " + argv[i];
			}

			continue;
		}

		// specify ROM starting address
		if((argv[i][0] == '-' || argv[i][0] == '/') && Utils::str_toupper(std::string(argv[i] + 1)) == "ROM_START")
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing ROM starting address";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong ROM starting address";
				}
				_global_settings.SetROMStart(n);
				args = args + " -rom_start " + argv[i];
			}

			continue;
		}

		// output source lines
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'S' || argv[i][1] == 's') &&
			argv[i][2] == 0)
		{
			out_src_lines = true;
			continue;
		}

		// specify stack size
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'S' || argv[i][1] == 's') &&
			(argv[i][2] == 'S' || argv[i][2] == 's') &&
			argv[i][3] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing stack size";
			}
			else
			{
				i++;
				auto len = std::strlen(argv[i]);
				std::wstring s(argv[i], argv[i] + len);
				int32_t n = 0;
				auto err = Utils::str2int32(s, n);
				if(err != B1_RES_OK || n < 0)
				{
					args_error = true;
					args_error_txt = "wrong stack size";
				}
				stack_size = n;
			}

			continue;
		}

		// target (the only supported target is RV32)
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'T' || argv[i][1] == 't') &&
			argv[i][2] == 0)
		{
			if(i == argc - 1)
			{
				args_error = true;
				args_error_txt = "missing target";
			}
			else
			{
				i++;
				if(Utils::str_toupper(Utils::str_trim(argv[i])) != "RV32")
				{
					args_error = true;
					args_error_txt = "invalid target";
				}
			}

			continue;
		}

		// print compiler version
		if ((argv[i][0] == '-' || argv[i][0] == '/') &&
			(argv[i][1] == 'V' || argv[i][1] == 'v') &&
			argv[i][2] == 0)
		{
			print_version = true;
			continue;
		}

		break;
	}


	_global_settings.SetTargetName("RV32");
	_global_settings.SetMCUName(MCU_name);
	_global_settings.SetLibDirRoot(lib_dir);

	// load target-specific stuff
	if(!select_target(global_settings))
	{
		args_error = true;
		args_error_txt = "invalid target";
	}

	if((args_error || i == argc) && !(print_version))
	{
		c1rv32_print_version(stderr);
		if(args_error)
		{
			std::fputs("\nerror: ", stderr);
			std::fputs(args_error_txt.c_str(), stderr);
			std::fputs("\n", stderr);
		}
		else
		{
			std::fputs("\nerror: missing file name\n", stderr);
		}
		std::fputs("\nusage: ", stderr);
		std::fputs(B1_PROJECT_NAME, stderr);
		std::fputs(" [options] filename\n", stderr);
		std::fputs("options:\n", stderr);
		std::fputs("-d or /d - print error description\n", stderr);
		std::fputs("-ex or /ex - specify RISC-V MCU extensions (default IC), e.g.: -ex EC\n", stderr);
		std::fputs("-hs or /hs - set heap size (in bytes), e.g. -hs 1024\n", stderr);
		std::fputs("-l or /l - libraries directory, e.g. -l \"../lib\"\n", stderr);
		std::fputs("-m or /m - specify MCU name, e.g. -m CH32V003F4\n", stderr);
		std::fputs("-mu or /mu - print memory usage\n", stderr);
		std::fputs("-na or /na - don't run assembler\n", stderr);
		std::fputs("-no or /no - disable optimizations\n", stderr);
		std::fputs("-o or /o - output file name, e.g.: -o out.asm\n", stderr);
		std::fputs("-op or /op - specify option (EXPLICIT, BASE1 or NOCHECK), e.g. -op NOCHECK\n", stderr);
		std::fputs("-ram_size or /ram_size - specify RAM size, e.g.: -ram_size 0x800\n", stderr);
		std::fputs("-ram_start or /ram_start - specify RAM starting address, e.g.: -ram_start 0x20000000\n", stderr);
		std::fputs("-rom_size or /rom_size - specify ROM size, e.g.: -rom_size 0x4000\n", stderr);
		std::fputs("-rom_start or /rom_start - specify ROM starting address, e.g.: -rom_start 0x0\n", stderr);
		std::fputs("-s or /s - output source lines\n", stderr);
		std::fputs("-ss or /ss - set stack size (in bytes), e.g. -ss 256\n", stderr);
		std::fputs("-t or /t - set target (default RV32), e.g.: -t RV32\n", stderr);
		std::fputs("-v or /v - show compiler version\n", stderr);
		return 1;
	}


	if(print_version)
	{
		// just print version and stop executing
		c1rv32_print_version(stdout);
		return 0;
	}


	// list of source files
	std::vector<std::string> src_files;
	for(int j = i; j < argc; j++)
	{
		src_files.push_back(argv[j]);
	}

	_global_settings.InitLibDirs();

	// read settings file if specified
	if(!MCU_name.empty())
	{
		bool cfg_file_read = false;

		auto file_name = _global_settings.GetLibFileName(MCU_name, ".cfg");
		if(!file_name.empty())
		{
			auto err = static_cast<C1_T_ERROR>(_global_settings.Read(file_name));
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				c1_print_error(err, -1, file_name, print_err_desc);
				return 2;
			}
			cfg_file_read = true;

			std::wstring ext;
			_global_settings.GetValue(L"EXTENSIONS", ext);
			if(!ext.empty())
			{
				extensions = Utils::str_toupper(Utils::wstr2str(ext));
			}
		}

		// initialize library directories a time more to take into account additional ones read from cfg file
		_global_settings.InitLibDirs();

		file_name = _global_settings.GetLibFileName(MCU_name, ".io");
		if(!file_name.empty())
		{
			auto err = static_cast<C1_T_ERROR>(_global_settings.ReadIoSettings(file_name));
			if(err != C1_T_ERROR::C1_RES_OK)
			{
				c1_print_error(err, -1, file_name, print_err_desc);
				return 3;
			}
			cfg_file_read = true;
		}

		if(!cfg_file_read)
		{
			//warning: unknown MCU name
			c1_print_warnings(std::vector<std::tuple<int32_t, std::string, C1_T_WARNING>>({ std::make_tuple((int32_t)-1, MCU_name, C1_T_WARNING::C1_WRN_WUNKNMCU) }));
		}
	}


	_B1C_consts[L"__EXTENSIONS"].first = extensions;

	// parse extensions
	_global_settings.SetEmbedded(false);
	auto z = extensions.find('Z');
	auto e = extensions.rfind('I', z);
	if(e != std::string::npos)
	{
		extensions.erase(e, 1);
	}
	else
	{
		e = extensions.rfind('E', z);
		if(e != std::string::npos)
		{
			extensions.erase(e, 1);
			_global_settings.SetEmbedded();
		}
	}

	_global_settings.SetCompressed(false);
	z = extensions.find('Z');
	e = extensions.rfind('C', z);
	if(e != std::string::npos)
	{
		extensions.erase(e, 1);
		_global_settings.SetCompressed();
	}

	_global_settings.SetMultiplication(false);
	_global_settings.SetDivision(false);
	z = extensions.find('Z');
	e = extensions.rfind('M', z);
	if(e != std::string::npos)
	{
		extensions.erase(e, 1);
		_global_settings.SetMultiplication();
		_global_settings.SetDivision();
	}

	e = extensions.find("ZMMUL");
	if(e != std::string::npos)
	{
		extensions.erase(e, 5);
		_global_settings.SetMultiplication();
	}

	extensions = Utils::str_ltrim(extensions, "_");

	if(!extensions.empty())
	{
		c1_print_warning(C1_T_WARNING::C1_WRN_WUNKMCUEX, -1, "", _global_settings.GetPrintWarningDesc());
	}


	if(heap_size >= 0)
	{
		_global_settings.SetHeapSize(heap_size);
	}

	if(stack_size >= 0)
	{
		_global_settings.SetStackSize(stack_size);
	}

	// prepare output file name
	if(ofn.empty())
	{
		// no output file, use input file's directory and name but with asm extension
		ofn = src_files.front();
		auto delpos = ofn.find_last_of("\\/");
		auto pntpos = ofn.find_last_of('.');
		if(pntpos != std::string::npos && (delpos == std::string::npos || pntpos > delpos))
		{
			ofn.erase(pntpos, std::string::npos);
		}
		ofn += ".asm";
	}
	else
	if(ofn.back() == '\\' || ofn.back() == '/')
	{
		// output directory only, use input file name but with asm extension
		std::string tmp = src_files.front();
		auto delpos = tmp.find_last_of("\\/");
		if(delpos != std::string::npos)
		{
			tmp.erase(0, delpos + 1);
		}
		auto pntpos = tmp.find_last_of('.');
		if(pntpos != std::string::npos)
		{
			tmp.erase(pntpos, std::string::npos);
		}
		tmp += ".asm";
		ofn += tmp;
	}


	_B1C_consts[L"__TARGET_NAME"].first = "RV32";
	_B1C_consts[L"__MCU_NAME"].first = MCU_name;


	C1RV32Compiler c1rv32(out_src_lines, opt_nocheck);

	std::set<std::wstring> undef;
	std::set<std::wstring> resolved;
	
	std::vector<std::wstring> init;
	
	init.push_back(L"__INI_STK");
	init.push_back(L"__INI_SYS");
	init.push_back(L"__INI_DATA");

	bool code_init = false;

	bool first_run = true;

	while(true)
	{
		auto err = c1rv32.Load(src_files);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, c1rv32.GetCurrLineNum(), c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 4;
			break;
		}

		err = c1rv32.Compile();
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, c1rv32.GetCurrLineNum(), c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 5;
			break;
		}

		err = c1rv32.WriteCode(code_init, code_init ? 0 : 1);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, c1rv32.GetCurrLineNum(), c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 6;
			break;
		}

		if(first_run)
		{
			if(!no_opt)
			{
				retcode = optimize(c1rv32, opt_log_file_name, print_err_desc);
				if(retcode != 0)
				{
					return retcode;
				}
			}

			first_run = false;
		}

		c1rv32.AddFunctionsSymbols();

		err = c1rv32.GetUndefinedSymbols(undef);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, -1, c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 7;
			break;
		}

		err = c1rv32.GetResolvedSymbols(resolved);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, -1, c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 8;
			break;
		}

		err = c1rv32.GetInitFiles(init);
		if(err != C1_T_ERROR::C1_RES_OK)
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(err, -1, c1rv32.GetCurrFileName(), print_err_desc);
			retcode = 9;
			break;
		}

		for(const auto &r: resolved)
		{
			undef.erase(r);
		}

		for(const auto &i: init)
		{
			undef.erase(i);
		}

		src_files.clear();

		if(undef.empty())
		{
			for(const auto &fn: init)
			{
				if(resolved.find(fn) == resolved.end())
				{
					src_files.push_back(Utils::wstr2str(fn));
					break;
				}
			}
			if(src_files.empty())
			{
				break;
			}

			code_init = true;
		}
		else
		{
			src_files.push_back(Utils::wstr2str(*undef.begin()));
			code_init = false;
		}
		
		const auto err_file_name = src_files[0];

		src_files[0] = _global_settings.GetLibFileName(err_file_name, ".b1c");

		if(src_files[0].empty())
		{
			c1_print_warnings(c1rv32.GetWarnings());
			c1_print_error(C1_T_ERROR::C1_RES_EUNRESSYMBOL, -1, err_file_name, print_err_desc);
			retcode = 11;
			break;
		}

		if(undef.empty())
		{
			resolved.insert(Utils::str2wstr(err_file_name));
		}
		else
		{
			resolved.insert(*undef.begin());
			undef.erase(undef.begin());
		}
	}

	if(retcode != 0)
	{
		return retcode;
	}


	// write DAT stmts initialization
	auto err = c1rv32.WriteDATInit();
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		c1_print_warnings(c1rv32.GetWarnings());
		c1_print_error(err, -1, "", print_err_desc);
		retcode = 12;
		return retcode;
	}

	// write interrupt vector table
	err = c1rv32.WriteCodeInitBegin();
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		c1_print_warnings(c1rv32.GetWarnings());
		c1_print_error(err, -1, "", print_err_desc);
		retcode = 10;
		return retcode;
	}

	err = c1rv32.WriteCodeInitEnd();
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		c1_print_warnings(c1rv32.GetWarnings());
		c1_print_error(err, -1, "", print_err_desc);
		retcode = 13;
		return retcode;
	}

	if(!no_opt)
	{
		retcode = optimize(c1rv32, opt_log_file_name, print_err_desc);
		if(retcode != 0)
		{
			return retcode;
		}
	}

	err = c1rv32.Save(ofn);
	if(err != C1_T_ERROR::C1_RES_OK)
	{
		c1_print_warnings(c1rv32.GetWarnings());
		c1_print_error(err, -1, ofn, print_err_desc);
		retcode = 26;
		return retcode;
	}

	c1_print_warnings(c1rv32.GetWarnings());

	if(!no_asm)
	{
		std::fputs("running assembler...\n", stdout);
		std::fflush(stdout);
		std::fflush(stderr);

		std::string cwd = argv[0];
		auto delpos = cwd.find_last_of("\\/");
		if(delpos != std::string::npos)
		{
			cwd.erase(delpos + 1, std::string::npos);
		}
		else
		{
			cwd.clear();
		}

		int sc = std::system((cwd + "a1rv32" + args + " -f -a " + ofn).c_str());
		if(sc == -1)
		{
			std::perror("fail");
			retcode = 27;
		}
	}

	return retcode;
}
