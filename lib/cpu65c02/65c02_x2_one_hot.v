    task one_hot_vectors;
    begin
        // parallel states
        // RHS
        if (decoder_vector[`DECODER_RHS_ZP_IND])     rhs_zp_ind();
        if (decoder_vector[`DECODER_RHS_IMM])        rhs_imm();
        if (decoder_vector[`DECODER_RHS_ZP])         rhs_zp();
        if (decoder_vector[`DECODER_RHS_ZPX])        rhs_zpx();
        if (decoder_vector[`DECODER_RHS_ZPY])        rhs_zpy();
        if (decoder_vector[`DECODER_RHS_ABS16])      rhs_abs16();
        if (decoder_vector[`DECODER_RHS_ABSX])       rhs_absx(1);
        if (decoder_vector[`DECODER_RHS_ABSY])       rhs_absy(1);
        if (decoder_vector[`DECODER_RHS_INDX])       rhs_indx();
        if (decoder_vector[`DECODER_RHS_INDY])       rhs_indy();

        // RETIREs
        if (decoder_vector[`DECODER_RETIRE_ADC])     retire_adc();
        if (decoder_vector[`DECODER_RETIRE_AND])     retire_and();
        if (decoder_vector[`DECODER_RETIRE_ASL_RMW]) retire_asl_rmw(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_BBRBBS])  retire_bbrbbs();
        if (decoder_vector[`DECODER_RETIRE_BIT])     retire_bit(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_CMP])     retire_cmp(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_INCDEC_RMW])  retire_incdec_rmw(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_BRANCH])  retire_branch();
        if (decoder_vector[`DECODER_RETIRE_EOR])     retire_eor();
        if (decoder_vector[`DECODER_RETIRE_LOAD])    retire_load(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_LSR])     retire_lsr_rmw(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_OR])      retire_or();
        if (decoder_vector[`DECODER_RETIRE_RMBSMB])  retire_rmbsmb();
        if (decoder_vector[`DECODER_RETIRE_SBC])     retire_sbc();
        if (decoder_vector[`DECODER_RETIRE_STACK])   retire_stack(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_STORE])   retire_store(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_TRBTSB])  retire_trbtsb(decoder_op3);
        if (decoder_vector[`DECODER_RETIRE_INDJMP])  retire_indirect_jmp();
        if (decoder_vector[`DECODER_RETIRE_INCDEC])  retire_incdec(decoder_op3);
    end
    endtask
