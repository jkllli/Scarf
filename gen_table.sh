ROOT_DIR=$(pwd)

EXP_DATASET=(
    #"arm32/clients"
    #"arm32/servers"
    #"arm32/utils/binutils"
    #"arm32/utils/coreutils"
    #"arm32/utils/findutils"
    #"armthumb/clients"
    #"armthumb/servers"
    "armthumb/utils/binutils"
    "armthumb/utils/coreutils"
    #"armthumb/utils/findutils"
)
EXP_DISAS=(
    #"BlockObjdump"
    #"BlockGhidra"
    #"BlockAngr"
    #"BlockRadare"
    #"BlockIda"
    #"BlockNinja"
    "BlockAmber"
)


for dataset in ${EXP_DATASET[@]}; do
    echo -e "[${DATE}] compare ${dataset}"
    mkdir -p ${ROOT_DIR}/compare
    for disas in ${EXP_DISAS[@]}; do
        for type in "Insts" "Funcs" "JmpTable"; do
            mkdir -p ${ROOT_DIR}/compare/${type}
            disasprefix=$disas
            if [ "${type}" == "Insts" ] && [ "${disas}" == "BlockIda" ]; then
                disasprefix="InstIda";
            fi
            bash ${ROOT_DIR}/amber-project/x86-sok/script/run_comp_inst_arm_mips.sh -d ${ROOT_DIR}/pbs/${dataset} -p ${disasprefix} -s ${ROOT_DIR}/amber-project/x86-sok/compare/compare${type}ArmMips.py -o ${ROOT_DIR}/compare/${type}
        done
        for result in $(find "${ROOT_DIR}/compare" -type f | grep -v ".py.log" | grep -v ".res"); do
        # e.g. result=~/compare/Insts/@~@data@arm32@clients@gcc_O2@git
            tmp_result=$result
            type=${result%/*}
            type=${type##*/}
            bin=${tmp_result##*@}
            tmp_result=${tmp_result%@*}
            opt=${tmp_result##*_}
            tmp_result=${tmp_result%_*}
            cc=${tmp_result##*@}
            pre=""
            rec=""
            if [ ${type} != "JmpTable" ]; then
                pre=$(cat ${result} | grep "Precision" | awk '{printf("%.6f",$2*100.0)}')
            else
                pre=$(cat ${result} | grep "Precision" | awk '{printf("%.6f",$3*100.0)}')
            fi
            if (($? != 0 || ${#pre} == 0)); then pre="N/A"; fi
            if [ ${type} != "JmpTable" ]; then
                rec=$(cat ${result} | grep "Recall" | awk '{printf("%.6f",$2*100.0)}')
            else
                rec=$(cat ${result} | grep "Recall" | awk '{printf("%.6f",$3*100.0)}')
            fi
            if (($? != 0 || ${#rec} == 0)); then rec="N/A"; fi
            echo "$result!!$pre!!$rec"
            mkdir -p ${ROOT_DIR}/compare/${disas}/${dataset}/${cc}_${opt}
            echo "${type},${bin},${pre},${rec}" >> ${ROOT_DIR}/compare/${disas}/${dataset}/${cc}_${opt}/all.res
        done
        rm -r ${ROOT_DIR}/compare/Insts
        rm -r ${ROOT_DIR}/compare/Funcs
        rm -r ${ROOT_DIR}/compare/JmpTable
    done
done