; gb_cpu.bb - Sharp LR35902 전체 명령어(0x00~0xFF) 및 0xCB 비트 연산 구현
Global regA = $01, regF = $B0
Global regB = $00, regC = $13
Global regD = $00, regE = $D8
Global regH = $01, regL = $4D
Global regSP = $FFFE
Global regPC = $0100
Global ime = 0
Global halted = 0

Const FLAG_Z = $80
Const FLAG_N = $40
Const FLAG_H = $20
Const FLAG_C = $10

Function FetchByte()
    Local v = ReadMem(regPC)
    regPC = (regPC + 1) And $FFFF
    Return v
End Function

Function FetchWord()
    Local lo = FetchByte()
    Local hi = FetchByte()
    Return (hi Shl 8) Or lo
End Function

Function GetHL()
    Return ((regH Shl 8) Or regL) And $FFFF
End Function

Function SetHL(v)
    regH = (v Shr 8) And $FF
    regL = v And $FF
End Function

Function PushWord(v)
    regSP = (regSP - 2) And $FFFF
    WriteMem(regSP, v And $FF)
    WriteMem((regSP + 1) And $FFFF, (v Shr 8) And $FF)
End Function

Function PopWord()
    Local lo = ReadMem(regSP)
    Local hi = ReadMem((regSP + 1) And $FFFF)
    regSP = (regSP + 2) And $FFFF
    Return ((hi Shl 8) Or lo) And $FFFF
End Function

Function GetReg8(idx)
    Select idx
        Case 0 : Return regB
        Case 1 : Return regC
        Case 2 : Return regD
        Case 3 : Return regE
        Case 4 : Return regH
        Case 5 : Return regL
        Case 6 : Return ReadMem(GetHL())
        Case 7 : Return regA
    End Select
    Return 0
End Function

Function SetReg8(idx, val)
    val = val And $FF
    Select idx
        Case 0 : regB = val
        Case 1 : regC = val
        Case 2 : regD = val
        Case 3 : regE = val
        Case 4 : regH = val
        Case 5 : regL = val
        Case 6 : WriteMem(GetHL(), val)
        Case 7 : regA = val
    End Select
End Function

Function ALU_Add(val, carry)
    Local c = 0
    If carry And ((regF And FLAG_C) <> 0) Then c = 1
    Local res = regA + val + c
    regF = 0
    If (res And $FF) = 0 Then regF = regF Or FLAG_Z
    If ((regA And $0F) + (val And $0F) + c) > $0F Then regF = regF Or FLAG_H
    If res > $FF Then regF = regF Or FLAG_C
    regA = res And $FF
End Function

Function ALU_Sub(val, carry)
    Local c = 0
    If carry And ((regF And FLAG_C) <> 0) Then c = 1
    Local res = regA - val - c
    regF = FLAG_N
    If (res And $FF) = 0 Then regF = regF Or FLAG_Z
    If ((regA And $0F) - (val And $0F) - c) < 0 Then regF = regF Or FLAG_H
    If res < 0 Then regF = regF Or FLAG_C
    regA = res And $FF
End Function

Function ALU_And(val)
    regA = (regA And val) And $FF
    regF = FLAG_H
    If regA = 0 Then regF = regF Or FLAG_Z
End Function

Function ALU_Xor(val)
    regA = (regA Xor val) And $FF
    regF = 0
    If regA = 0 Then regF = FLAG_Z
End Function

Function ALU_Or(val)
    regA = (regA Or val) And $FF
    regF = 0
    If regA = 0 Then regF = FLAG_Z
End Function

Function ALU_Cp(val)
    Local res = regA - val
    regF = FLAG_N
    If (res And $FF) = 0 Then regF = regF Or FLAG_Z
    If ((regA And $0F) - (val And $0F)) < 0 Then regF = regF Or FLAG_H
    If res < 0 Then regF = regF Or FLAG_C
End Function

Function ALU_Inc(val)
    Local res = (val + 1) And $FF
    regF = regF And FLAG_C
    If res = 0 Then regF = regF Or FLAG_Z
    If ((val And $0F) + 1) > $0F Then regF = regF Or FLAG_H
    Return res
End Function

Function ALU_Dec(val)
    Local res = (val - 1) And $FF
    regF = (regF And FLAG_C) Or FLAG_N
    If res = 0 Then regF = regF Or FLAG_Z
    If ((val And $0F) - 1) < 0 Then regF = regF Or FLAG_H
    Return res
End Function

Function AddHL16(val)
    Local hl = GetHL()
    Local res = hl + val
    regF = regF And FLAG_Z
    If ((hl And $0FFF) + (val And $0FFF)) > $0FFF Then regF = regF Or FLAG_H
    If res > $FFFF Then regF = regF Or FLAG_C
    SetHL(res)
End Function

Function CheckCond(cc)
    Select cc
        Case 0 : Return (regF And FLAG_Z) = 0
        Case 1 : Return (regF And FLAG_Z) <> 0
        Case 2 : Return (regF And FLAG_C) = 0
        Case 3 : Return (regF And FLAG_C) <> 0
    End Select
    Return False
End Function

Function StepCPU()
    If halted Then Return 4
    
    Local op = FetchByte()
    Local r1 = (op Shr 3) And 7
    Local r2 = op And 7
    Local w, v, offset, cFlag
    
    If op >= $40 And op <= $7F Then
        If op = $76 Then
            halted = 1
            Return 4
        EndIf
        SetReg8(r1, GetReg8(r2))
        If r1 = 6 Or r2 = 6 Then Return 8
        Return 4
    EndIf
    
    If op >= $80 And op <= $BF Then
        v = GetReg8(r2)
        Select r1
            Case 0 : ALU_Add(v, False)
            Case 1 : ALU_Add(v, True)
            Case 2 : ALU_Sub(v, False)
            Case 3 : ALU_Sub(v, True)
            Case 4 : ALU_And(v)
            Case 5 : ALU_Xor(v)
            Case 6 : ALU_Or(v)
            Case 7 : ALU_Cp(v)
        End Select
        If r2 = 6 Then Return 8
        Return 4
    EndIf
    
    Select op
        Case $00 : Return 4
        
        Case $01 : w = FetchWord() : regB = (w Shr 8) And $FF : regC = w And $FF : Return 12
        Case $11 : w = FetchWord() : regD = (w Shr 8) And $FF : regE = w And $FF : Return 12
        Case $21 : SetHL(FetchWord()) : Return 12
        Case $31 : regSP = FetchWord() : Return 12
        
        Case $02 : WriteMem((regB Shl 8) Or regC, regA) : Return 8
        Case $12 : WriteMem((regD Shl 8) Or regE, regA) : Return 8
        Case $22 : w = GetHL() : WriteMem(w, regA) : SetHL(w + 1) : Return 8
        Case $32 : w = GetHL() : WriteMem(w, regA) : SetHL(w - 1) : Return 8
        Case $0A : regA = ReadMem((regB Shl 8) Or regC) : Return 8
        Case $1A : regA = ReadMem((regD Shl 8) Or regE) : Return 8
        Case $2A : w = GetHL() : regA = ReadMem(w) : SetHL(w + 1) : Return 8
        Case $3A : w = GetHL() : regA = ReadMem(w) : SetHL(w - 1) : Return 8
        
        Case $03 : w = (((regB Shl 8) Or regC) + 1) And $FFFF : regB = (w Shr 8) And $FF : regC = w And $FF : Return 8
        Case $13 : w = (((regD Shl 8) Or regE) + 1) And $FFFF : regD = (w Shr 8) And $FF : regE = w And $FF : Return 8
        Case $23 : SetHL(GetHL() + 1) : Return 8
        Case $33 : regSP = (regSP + 1) And $FFFF : Return 8
        Case $0B : w = (((regB Shl 8) Or regC) - 1) And $FFFF : regB = (w Shr 8) And $FF : regC = w And $FF : Return 8
        Case $1B : w = (((regD Shl 8) Or regE) - 1) And $FFFF : regD = (w Shr 8) And $FF : regE = w And $FF : Return 8
        Case $2B : SetHL(GetHL() - 1) : Return 8
        Case $3B : regSP = (regSP - 1) And $FFFF : Return 8
        
        Case $04, $0C, $14, $1C, $24, $2C, $34, $3C
            SetReg8(r1, ALU_Inc(GetReg8(r1)))
            If r1 = 6 Then Return 12
            Return 4
        Case $05, $0D, $15, $1D, $25, $2D, $35, $3D
            SetReg8(r1, ALU_Dec(GetReg8(r1)))
            If r1 = 6 Then Return 12
            Return 4
            
        Case $06, $0E, $16, $1E, $26, $2E, $36, $3E
            SetReg8(r1, FetchByte())
            If r1 = 6 Then Return 12
            Return 8
            
        Case $07
            cFlag = (regA Shr 7) And 1
            regA = ((regA Shl 1) Or cFlag) And $FF
            regF = 0 : If cFlag Then regF = FLAG_C
            Return 4
        Case $0F
            cFlag = regA And 1
            regA = ((regA Shr 1) Or (cFlag Shl 7)) And $FF
            regF = 0 : If cFlag Then regF = FLAG_C
            Return 4
        Case $17
            cFlag = (regA Shr 7) And 1
            Local oldC = 0 : If (regF And FLAG_C) Then oldC = 1
            regA = ((regA Shl 1) Or oldC) And $FF
            regF = 0 : If cFlag Then regF = FLAG_C
            Return 4
        Case $1F
            cFlag = regA And 1
            Local oldC2 = 0 : If (regF And FLAG_C) Then oldC2 = $80
            regA = ((regA Shr 1) Or oldC2) And $FF
            regF = 0 : If cFlag Then regF = FLAG_C
            Return 4
            
        Case $09 : AddHL16((regB Shl 8) Or regC) : Return 8
        Case $19 : AddHL16((regD Shl 8) Or regE) : Return 8
        Case $29 : AddHL16(GetHL()) : Return 8
        Case $39 : AddHL16(regSP) : Return 8
        
        Case $08
            w = FetchWord()
            WriteMem(w, regSP And $FF)
            WriteMem((w + 1) And $FFFF, (regSP Shr 8) And $FF)
            Return 20
            
        Case $10 : FetchByte() : Return 4
        Case $27
            Local adjust = 0
            If (regF And FLAG_N) = 0 Then
                If ((regF And FLAG_H) <> 0) Or ((regA And $0F) > 9) Then adjust = adjust Or $06
                If ((regF And FLAG_C) <> 0) Or (regA > $99) Then adjust = adjust Or $60 : regF = regF Or FLAG_C
                regA = (regA + adjust) And $FF
            Else
                If (regF And FLAG_H) <> 0 Then adjust = adjust Or $06
                If (regF And FLAG_C) <> 0 Then adjust = adjust Or $60
                regA = (regA - adjust) And $FF
            EndIf
            regF = regF And (~(FLAG_Z Or FLAG_H))
            If regA = 0 Then regF = regF Or FLAG_Z
            Return 4
        Case $2F
            regA = (~regA) And $FF
            regF = regF Or FLAG_N Or FLAG_H
            Return 4
        Case $37
            regF = (regF And FLAG_Z) Or FLAG_C
            Return 4
        Case $3F
            cFlag = (regF Xor FLAG_C) And FLAG_C
            regF = (regF And FLAG_Z) Or cFlag
            Return 4
            
        Case $18
            offset = FetchByte() : If offset > 127 Then offset = offset - 256
            regPC = (regPC + offset) And $FFFF : Return 12
        Case $20, $28, $30, $38
            offset = FetchByte() : If offset > 127 Then offset = offset - 256
            If CheckCond((op Shr 3) And 3) Then
                regPC = (regPC + offset) And $FFFF : Return 12
            EndIf
            Return 8
            
        Case $C3 : regPC = FetchWord() : Return 16
        Case $E9 : regPC = GetHL() : Return 4
        Case $C2, $CA, $D2, $DA
            w = FetchWord()
            If CheckCond((op Shr 3) And 3) Then regPC = w : Return 16
            Return 12
            
        Case $CD
            w = FetchWord() : PushWord(regPC) : regPC = w : Return 24
        Case $C4, $CC, $D4, $DC
            w = FetchWord()
            If CheckCond((op Shr 3) And 3) Then PushWord(regPC) : regPC = w : Return 24
            Return 12
            
        Case $C9 : regPC = PopWord() : Return 16
        Case $D9 : regPC = PopWord() : ime = 1 : Return 16
        Case $C0, $C8, $D0, $D8
            If CheckCond((op Shr 3) And 3) Then regPC = PopWord() : Return 20
            Return 8
            
        Case $C7, $CF, $D7, $DF, $E7, $EF, $F7, $FF
            PushWord(regPC)
            regPC = op And $38
            Return 16
            
        Case $C5 : PushWord((regB Shl 8) Or regC) : Return 16
        Case $D5 : PushWord((regD Shl 8) Or regE) : Return 16
        Case $E5 : PushWord(GetHL()) : Return 16
        Case $F5 : PushWord((regA Shl 8) Or (regF And $F0)) : Return 16
        Case $C1 : w = PopWord() : regB = (w Shr 8) And $FF : regC = w And $FF : Return 12
        Case $D1 : w = PopWord() : regD = (w Shr 8) And $FF : regE = w And $FF : Return 12
        Case $E1 : SetHL(PopWord()) : Return 12
        Case $F1 : w = PopWord() : regA = (w Shr 8) And $FF : regF = w And $F0 : Return 12
        
        Case $C6 : ALU_Add(FetchByte(), False) : Return 8
        Case $CE : ALU_Add(FetchByte(), True)  : Return 8
        Case $D6 : ALU_Sub(FetchByte(), False) : Return 8
        Case $DE : ALU_Sub(FetchByte(), True)  : Return 8
        Case $E6 : ALU_And(FetchByte())        : Return 8
        Case $EE : ALU_Xor(FetchByte())        : Return 8
        Case $F6 : ALU_Or(FetchByte())         : Return 8
        Case $FE : ALU_Cp(FetchByte())         : Return 8
        
        Case $E0 : WriteMem($FF00 + FetchByte(), regA) : Return 12
        Case $F0 : regA = ReadMem($FF00 + FetchByte()) : Return 12
        Case $E2 : WriteMem($FF00 + regC, regA) : Return 8
        Case $F2 : regA = ReadMem($FF00 + regC) : Return 8
        Case $EA : WriteMem(FetchWord(), regA) : Return 16
        Case $FA : regA = ReadMem(FetchWord()) : Return 16
        
        Case $E8
            offset = FetchByte() : If offset > 127 Then offset = offset - 256
            regF = 0
            If ((regSP And $0F) + (offset And $0F)) > $0F Then regF = regF Or FLAG_H
            If ((regSP And $FF) + (offset And $FF)) > $FF Then regF = regF Or FLAG_C
            regSP = (regSP + offset) And $FFFF
            Return 16
        Case $F8
            offset = FetchByte() : If offset > 127 Then offset = offset - 256
            regF = 0
            If ((regSP And $0F) + (offset And $0F)) > $0F Then regF = regF Or FLAG_H
            If ((regSP And $FF) + (offset And $FF)) > $FF Then regF = regF Or FLAG_C
            SetHL(regSP + offset)
            Return 12
        Case $F9 : regSP = GetHL() : Return 8
        Case $F3 : ime = 0 : Return 4
        Case $FB : ime = 1 : Return 4
        
        Case $CB : Return ExecuteCB(FetchByte())
    End Select
    
    Return 4
End Function

Function ExecuteCB(cbOp)
    Local group = (cbOp Shr 6) And 3
    Local bitIdx = (cbOp Shr 3) And 7
    Local regIdx = cbOp And 7
    Local val = GetReg8(regIdx)
    Local res = 0, cFlag = 0, oldC = 0
    
    Select group
        Case 0
            Select bitIdx
                Case 0
                    cFlag = (val Shr 7) And 1
                    res = ((val Shl 1) Or cFlag) And $FF
                Case 1
                    cFlag = val And 1
                    res = ((val Shr 1) Or (cFlag Shl 7)) And $FF
                Case 2
                    cFlag = (val Shr 7) And 1
                    If (regF And FLAG_C) Then oldC = 1
                    res = ((val Shl 1) Or oldC) And $FF
                Case 3
                    cFlag = val And 1
                    If (regF And FLAG_C) Then oldC = $80
                    res = ((val Shr 1) Or oldC) And $FF
                Case 4
                    cFlag = (val Shr 7) And 1
                    res = (val Shl 1) And $FF
                Case 5
                    cFlag = val And 1
                    res = ((val Shr 1) Or (val And $80)) And $FF
                Case 6
                    cFlag = 0
                    res = (((val And $0F) Shl 4) Or ((val Shr 4) And $0F)) And $FF
                Case 7
                    cFlag = val And 1
                    res = (val Shr 1) And $FF
            End Select
            
            regF = 0
            If res = 0 Then regF = regF Or FLAG_Z
            If cFlag Then regF = regF Or FLAG_C
            SetReg8(regIdx, res)
            If regIdx = 6 Then Return 16
            Return 8
            
        Case 1
            regF = (regF And FLAG_C) Or FLAG_H
            If (val And (1 Shl bitIdx)) = 0 Then regF = regF Or FLAG_Z
            If regIdx = 6 Then Return 12
            Return 8
            
        Case 2
            res = val And (~(1 Shl bitIdx))
            SetReg8(regIdx, res)
            If regIdx = 6 Then Return 16
            Return 8
            
        Case 3
            res = val Or (1 Shl bitIdx)
            SetReg8(regIdx, res)
            If regIdx = 6 Then Return 16
            Return 8
    End Select
    
    Return 8
End Function