#!/bin/bash

ROOT_DIR=$(pwd)
AMBER="${ROOT_DIR}/amber/build/amber-analysis"
AMBER_DATA_DIR="${ROOT_DIR}/amber-data"
RESULT_DIR="${ROOT_DIR}/amber-result"

EXP_OPT=(
    "O2"
    "O3"
    "Os"
    "Of"
)
EXP_CC=(
    "gcc"
    "clang"
)
EXP_DATASET=(
    "arm32/clients"
    "arm32/servers"
    "arm32/utils/binutils"
    "arm32/utils/coreutils"
    "arm32/utils/findutils"
    #"armthumb/clients"
    #"armthumb/servers"
    "armthumb/utils/binutils"
    "armthumb/utils/coreutils"
    #"armthumb/utils/findutils"
)
TIMEOUT=3600

DATE=$(date +%Y-%m-%d)

build() {
    cd ./amber
    echo -e "building..."
    rm -r build
    mkdir build
    cd build
    cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo ..
    cmake --build . -j 4
    cd ${ROOT_DIR}
    echo -e "done"
}

run_amber() {
    echo -e "[${DATE}] run amber..."
    for dataset in ${EXP_DATASET[@]}; do
        for cc in ${EXP_CC[@]}; do
            for opt in ${EXP_OPT[@]}; do
                echo -e "[${DATE}] run on ${dataset}(${cc}_${opt})"
                OUTPUT_DIR="${RESULT_DIR}/${DATE}/${dataset}/${cc}_${opt}"
                mkdir -p "${OUTPUT_DIR}"
                for bin in $(find "${AMBER_DATA_DIR}/${dataset}/${cc}_${opt}_strip" -type f | grep ".strip\$"); do
                    echo -e "[${DATE}] run on ${dataset}(${cc}_${opt})/$(basename ${bin})"
                    timeout ${TIMEOUT} ${AMBER} "${AMBER_DATA_DIR}/sla" ${bin} ${OUTPUT_DIR}
                    case $? in
                        0)
                            echo "Binary completed successfully."
                            ;;
                        124)
                            echo "Timeout: Binary execution took too long. Terminating..."
                            echo $bin >> "${RESULT_DIR}/${DATE}/timeout.txt"
                            ;;
                        *)
                            echo "Binary exited with an error or was terminated manually."
                            echo $bin >> "${RESULT_DIR}/${DATE}/crash.txt"
                            ;;
                    esac
                done
            done
        done
    done
    echo -e "[${DATE}] done"
}

compare() {
    echo -e "[${DATE}] compare..."
    for dataset in ${EXP_DATASET[@]}; do
        for cc in ${EXP_CC[@]}; do
            for opt in ${EXP_OPT[@]}; do
                echo -e "[${DATE}] cp pbs of ${dataset}(${cc}_${opt})"
                OUTPUT_DIR="${RESULT_DIR}/${DATE}/${dataset}/${cc}_${opt}"
                cp -r ${OUTPUT_DIR}/*.pb ${AMBER_DATA_DIR}/${dataset}/${cc}_${opt}_strip
            done
        done
    done
    for dataset in ${EXP_DATASET[@]}; do
        echo -e "[${DATE}] compare ${dataset}"
        mkdir ${ROOT_DIR}/tmp
        for type in "Insts" "Funcs" "JmpTable"; do
            mkdir ${ROOT_DIR}/tmp/${type}
            bash ${ROOT_DIR}/x86-sok/script/run_comp_inst_arm_mips.sh -d ${AMBER_DATA_DIR}/${dataset} -p BlockAmber -s ${ROOT_DIR}/x86-sok/compare/compare${type}ArmMips.py -o ${ROOT_DIR}/tmp/${type}
        done
        for result in $(find "${ROOT_DIR}/tmp" -type f | grep -v ".py.log"); do
            # e.g. result=~/tmp/Insts/@~@data@arm32@clients@gcc_O2@git
            tmp_result=$result
            type=${result%/*}
            type=${type##*/}
            bin=${tmp_result##*@}
            tmp_result=${tmp_result%@*}
            opt=${tmp_result##*_}
            tmp_result=${tmp_result%_*}
            cc=${tmp_result##*@}
            cp $result ${RESULT_DIR}/${DATE}/${dataset}/${cc}_${opt}/${bin}.strip_cmp_${type}.log
        done
        rm -r ${ROOT_DIR}/tmp
    done
    for dataset in ${EXP_DATASET[@]}; do
        for cc in ${EXP_CC[@]}; do
            for opt in ${EXP_OPT[@]}; do
                echo -e "[${DATE}] rm legacy pbs of ${dataset}(${cc}_${opt})"
                OUTPUT_DIR="${RESULT_DIR}/${DATE}/${dataset}/${cc}_${opt}"
                for pb in $(find "${AMBER_DATA_DIR}/${dataset}/${cc}_${opt}_strip" -type f | grep ".pb"); do
                    echo -e "[${DATE}] rm ${dataset}(${cc}_${opt})/$(basename ${pb})"
                    rm ${pb}
                done
            done
        done
    done
    echo -e "[${DATE}] done"
}

gen_csv() {
    CSV_PATH=${RESULT_DIR}/${DATE}/result.csv
    touch "${CSV_PATH}"
    echo -n "dataset, program" >> ${CSV_PATH}
    for cc in ${EXP_CC[@]}; do
        for opt in ${EXP_OPT[@]}; do
            echo -n ",${cc}/${opt}" >> ${CSV_PATH}
        done
    done
    echo -en "\n" >> ${CSV_PATH}
    for dataset in ${EXP_DATASET[@]}; do
        echo -e "[${DATE}] write ${dataset} to csv"
        for bin in $(find "${RESULT_DIR}/${DATE}/${dataset}" -type f -print0 | xargs -0 -n1 -- basename | grep "BlockAmber" | sort | uniq); do
            echo -n "${dataset}" >> ${CSV_PATH}
            bin=${bin##*_}
            bin=${bin%.*}
            bin=${bin%.*}
            echo -e "[${DATE}] write ${bin}"
            echo -n ",${bin}" >> ${CSV_PATH}
            for cc in ${EXP_CC[@]}; do
                for opt in ${EXP_OPT[@]}; do
                    OUTPUT_DIR="${RESULT_DIR}/${DATE}/${dataset}/${cc}_${opt}"
                    inst_file=${OUTPUT_DIR}/${bin}.strip_cmp_Insts.log
                    inst_pre=$(cat ${inst_file} | grep "Precision" | awk '{printf("%.3f",$2*100.0)}')
                    if (($? != 0 || ${#inst_pre} == 0)); then inst_pre="N/A"; fi
                    inst_rec=$(cat ${inst_file} | grep "Recall" | awk '{printf("%.3f",$2*100.0)}')
                    if (($? != 0 || ${#inst_rec} == 0)); then inst_rec="N/A"; fi
                    func_file=${OUTPUT_DIR}/${bin}.strip_cmp_Funcs.log
                    func_pre=$(cat ${func_file} | grep "Precision" | awk '{printf("%.3f",$2*100.0)}')
                    if (($? != 0 || ${#func_pre} == 0)); then func_pre="N/A"; fi
                    func_rec=$(cat ${func_file} | grep "Recall" | awk '{printf("%.3f",$2*100.0)}')
                    if (($? != 0 || ${#func_rec} == 0)); then func_rec="N/A"; fi
                    jmptbl_file=${OUTPUT_DIR}/${bin}.strip_cmp_JmpTable.log
                    jmptbl_pre=$(cat ${jmptbl_file} | grep "Precision" | awk '{printf("%.3f",$3*100.0)}')
                    if (($? != 0 || ${#jmptbl_pre} == 0)); then jmptbl_pre="N/A"; fi
                    jmptbl_rec=$(cat ${jmptbl_file} | grep "Recall" | awk '{printf("%.3f",$3*100.0)}')
                    if (($? != 0 || ${#jmptbl_rec} == 0)); then jmptbl_rec="N/A"; fi
                    echo -n ",[$inst_pre%/$inst_rec%][$func_pre%/$func_rec%][$jmptbl_pre%/$jmptbl_rec%]" >> ${CSV_PATH}
                done
            done
            echo -en "\n" >> ${CSV_PATH}
        done	
    done
}

DO_BUILD=0
DO_RUN=0
DO_COMPARE=0
DO_OUTPUT=0

while getopts "brco" opt
do
    case $opt in
        b)
            DO_BUILD=1
            ;;
        r)
            DO_RUN=1
            ;;
        c)
            DO_COMPARE=1
            ;;
        o)
            DO_OUTPUT=1
            ;;
    esac
done

if [[ $DO_BUILD == 1 ]]; then build; fi
if [[ $DO_RUN == 1 ]]; then run_amber; fi
if [[ $DO_COMPARE == 1 ]]; then compare; fi
if [[ $DO_OUTPUT == 1 ]]; then gen_csv; fi