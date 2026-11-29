; gb_apu.bb - 디스크 I/O 없는 Win32 waveOut 직접 메모리 스트리밍 APU
Const SAMPLE_RATE = 44100
Const SAMPLES_PER_FRAME = 735
Const BUFFER_BYTES = 2940
Const NUM_AUDIO_BUFS = 4
Const CYCLES_PER_SAMPLE# = 4194304.0 / 44100.0

Const WHDR_DONE = $00000001
Const WAVE_MAPPER = -1

Global hWaveOutBank = CreateBank(4)
Global hWaveOut = 0

Dim waveHdrBank(NUM_AUDIO_BUFS - 1)
Global curAudioBuf = 0
Global sampleWriteIdx = 0

Global apuSampleClock# = 0.0
Global apuFrameSeqClock = 0
Global apuFrameSeqStep = 0

Dim dutyTable(3, 7)

Global ch1Enabled = 0, ch1Duty = 2, ch1DutyPos = 0
Global ch1Timer = 0, ch1Freq = 0
Global ch1Len = 0, ch1LenEnable = 0
Global ch1Vol = 0, ch1InitVol = 0, ch1EnvDir = 0, ch1EnvPeriod = 0, ch1EnvTimer = 0
Global ch1SweepPeriod = 0, ch1SweepDir = 0, ch1SweepShift = 0, ch1SweepTimer = 0, ch1SweepFreq = 0, ch1SweepEnabled = 0

Global ch2Enabled = 0, ch2Duty = 2, ch2DutyPos = 0
Global ch2Timer = 0, ch2Freq = 0
Global ch2Len = 0, ch2LenEnable = 0
Global ch2Vol = 0, ch2InitVol = 0, ch2EnvDir = 0, ch2EnvPeriod = 0, ch2EnvTimer = 0

Global ch3Enabled = 0, ch3Dac = 0, ch3Pos = 0
Global ch3Timer = 0, ch3Freq = 0
Global ch3Len = 0, ch3LenEnable = 0, ch3VolShift = 0

Global ch4Enabled = 0, ch4Lfsr = $7FFF
Global ch4Timer = 0, ch4DivCode = 0, ch4WidthMode = 0, ch4ClockShift = 0
Global ch4Len = 0, ch4LenEnable = 0
Global ch4Vol = 0, ch4InitVol = 0, ch4EnvDir = 0, ch4EnvPeriod = 0, ch4EnvTimer = 0

Function InitAPU()
    Local d0$ = "00000001"
    Local d1$ = "10000001"
    Local d2$ = "10000111"
    Local d3$ = "01111110"
    Local i
    For i = 0 To 7
        dutyTable(0, i) = Int(Mid$(d0$, i + 1, 1))
        dutyTable(1, i) = Int(Mid$(d1$, i + 1, 1))
        dutyTable(2, i) = Int(Mid$(d2$, i + 1, 1))
        dutyTable(3, i) = Int(Mid$(d3$, i + 1, 1))
    Next
    
    Local wfxBank = CreateBank(18)
    PokeShort wfxBank, 0, 1
    PokeShort wfxBank, 2, 2
    PokeInt   wfxBank, 4, SAMPLE_RATE
    PokeInt   wfxBank, 8, SAMPLE_RATE * 4
    PokeShort wfxBank, 12, 4
    PokeShort wfxBank, 14, 16
    PokeShort wfxBank, 16, 0
    
    Local res = waveOutOpen(hWaveOutBank, WAVE_MAPPER, wfxBank, 0, 0, 0)
    FreeBank wfxBank
    If res <> 0 Then RuntimeError "Win32 waveOutOpen 실패 (에러 코드: " + res + ")"
    hWaveOut = PeekInt(hWaveOutBank, 0)
    
    Local b
    For b = 0 To NUM_AUDIO_BUFS - 1
        waveHdrBank(b) = CreateBank(32 + BUFFER_BYTES)
        PokeInt waveHdrBank(b), 4, BUFFER_BYTES
        PokeInt waveHdrBank(b), 16, WHDR_DONE
    Next
    
    For i = 0 To 15
        PokeByte(memBank, $FF30 + i, $88)
    Next
End Function

Function GetBankAddress(bank)
    ; 자기 자신의 첫 바이트를 제자리에 복사(길이 1)하여 NULL 반환 없이 실제 32비트 주소 획득
    Return GetBankPtr(bank, bank, 1)
End Function

Function BindAndSubmitBuffer(bufIdx)
    Local hdr = waveHdrBank(bufIdx)
    If PeekInt(hdr, 0) = 0 Then
        Local addr = GetBankAddress(hdr)
        PokeInt hdr, 0, addr + 32
        waveOutPrepareHeader(hWaveOut, hdr, 32)
    EndIf
    
    Local flags = PeekInt(hdr, 16) And (~WHDR_DONE)
    PokeInt hdr, 16, flags
    waveOutWrite(hWaveOut, hdr, 32)
End Function

Function ShutdownAPU()
    If hWaveOut = 0 Then Return
    waveOutReset(hWaveOut)
    Local b
    For b = 0 To NUM_AUDIO_BUFS - 1
        If waveHdrBank(b) Then
            waveOutUnprepareHeader(hWaveOut, waveHdrBank(b), 32)
            FreeBank waveHdrBank(b)
        EndIf
    Next
    waveOutClose(hWaveOut)
    hWaveOut = 0
End Function

Function WriteAPURegister(addr, val)
    PokeByte(memBank, addr, val)
    
    Select addr
        Case $FF10
            ch1SweepPeriod = (val Shr 4) And 7
            ch1SweepDir    = (val Shr 3) And 1
            ch1SweepShift  = val And 7
        Case $FF11
            ch1Duty = (val Shr 6) And 3
            ch1Len  = 64 - (val And $3F)
        Case $FF12
            ch1InitVol   = (val Shr 4) And $0F
            ch1EnvDir    = (val Shr 3) And 1
            ch1EnvPeriod = val And 7
            If (val And $F8) = 0 Then ch1Enabled = 0
        Case $FF13
            ch1Freq = (ch1Freq And $700) Or val
        Case $FF14
            ch1Freq = (ch1Freq And $FF) Or ((val And 7) Shl 8)
            ch1LenEnable = (val Shr 6) And 1
            If (val And $80) Then
                ch1Enabled = 1
                If ch1Len = 0 Then ch1Len = 64
                ch1Timer = (2048 - ch1Freq) * 4
                ch1Vol = ch1InitVol
                ch1EnvTimer = ch1EnvPeriod
                ch1SweepFreq = ch1Freq
                ch1SweepTimer = ch1SweepPeriod : If ch1SweepTimer = 0 Then ch1SweepTimer = 8
                ch1SweepEnabled = (ch1SweepPeriod > 0) Or (ch1SweepShift > 0)
            EndIf
            
        Case $FF16
            ch2Duty = (val Shr 6) And 3
            ch2Len  = 64 - (val And $3F)
        Case $FF17
            ch2InitVol   = (val Shr 4) And $0F
            ch2EnvDir    = (val Shr 3) And 1
            ch2EnvPeriod = val And 7
            If (val And $F8) = 0 Then ch2Enabled = 0
        Case $FF18
            ch2Freq = (ch2Freq And $700) Or val
        Case $FF19
            ch2Freq = (ch2Freq And $FF) Or ((val And 7) Shl 8)
            ch2LenEnable = (val Shr 6) And 1
            If (val And $80) Then
                ch2Enabled = 1
                If ch2Len = 0 Then ch2Len = 64
                ch2Timer = (2048 - ch2Freq) * 4
                ch2Vol = ch2InitVol
                ch2EnvTimer = ch2EnvPeriod
            EndIf
            
        Case $FF1A
            ch3Dac = (val Shr 7) And 1
            If ch3Dac = 0 Then ch3Enabled = 0
        Case $FF1B
            ch3Len = 256 - val
        Case $FF1C
            ch3VolShift = (val Shr 5) And 3
        Case $FF1D
            ch3Freq = (ch3Freq And $700) Or val
        Case $FF1E
            ch3Freq = (ch3Freq And $FF) Or ((val And 7) Shl 8)
            ch3LenEnable = (val Shr 6) And 1
            If (val And $80) And (ch3Dac <> 0) Then
                ch3Enabled = 1
                If ch3Len = 0 Then ch3Len = 256
                ch3Timer = (2048 - ch3Freq) * 2
                ch3Pos = 0
            EndIf
            
        Case $FF20
            ch4Len = 64 - (val And $3F)
        Case $FF21
            ch4InitVol   = (val Shr 4) And $0F
            ch4EnvDir    = (val Shr 3) And 1
            ch4EnvPeriod = val And 7
            If (val And $F8) = 0 Then ch4Enabled = 0
        Case $FF22
            ch4ClockShift = (val Shr 4) And $0F
            ch4WidthMode  = (val Shr 3) And 1
            ch4DivCode    = val And 7
        Case $FF23
            ch4LenEnable = (val Shr 6) And 1
            If (val And $80) Then
                ch4Enabled = 1
                If ch4Len = 0 Then ch4Len = 64
                ch4Vol = ch4InitVol
                ch4EnvTimer = ch4EnvPeriod
                ch4Lfsr = $7FFF
                ch4Timer = GetNoisePeriod()
            EndIf
            
        Case $FF26
            If (val And $80) = 0 Then
                ch1Enabled = 0 : ch2Enabled = 0 : ch3Enabled = 0 : ch4Enabled = 0
            EndIf
    End Select
End Function

Function GetNoisePeriod()
    Local baseDiv = ch4DivCode Shl 4
    If baseDiv = 0 Then baseDiv = 8
    Return baseDiv Shl ch4ClockShift
End Function

Function UpdateAPU(cycles)
    Local nr52 = PeekByte(memBank, $FF26)
    If (nr52 And $80) = 0 Then Return
    
    apuFrameSeqClock = apuFrameSeqClock + cycles
    If apuFrameSeqClock >= 8192 Then
        apuFrameSeqClock = apuFrameSeqClock - 8192
        StepFrameSequencer()
    EndIf
    
    If ch1Enabled Then
        ch1Timer = ch1Timer - cycles
        While ch1Timer <= 0
            ch1Timer = ch1Timer + ((2048 - ch1Freq) * 4)
            ch1DutyPos = (ch1DutyPos + 1) And 7
        Wend
    EndIf
    
    If ch2Enabled Then
        ch2Timer = ch2Timer - cycles
        While ch2Timer <= 0
            ch2Timer = ch2Timer + ((2048 - ch2Freq) * 4)
            ch2DutyPos = (ch2DutyPos + 1) And 7
        Wend
    EndIf
    
    If ch3Enabled Then
        ch3Timer = ch3Timer - cycles
        While ch3Timer <= 0
            ch3Timer = ch3Timer + ((2048 - ch3Freq) * 2)
            ch3Pos = (ch3Pos + 1) And 31
        Wend
    EndIf
    
    If ch4Enabled Then
        ch4Timer = ch4Timer - cycles
        While ch4Timer <= 0
            ch4Timer = ch4Timer + GetNoisePeriod()
            Local xorBit = (ch4Lfsr And 1) Xor ((ch4Lfsr Shr 1) And 1)
            ch4Lfsr = (ch4Lfsr Shr 1) Or (xorBit Shl 14)
            If ch4WidthMode Then
                ch4Lfsr = (ch4Lfsr And (~$40)) Or (xorBit Shl 6)
            EndIf
        Wend
    EndIf
    
    apuSampleClock# = apuSampleClock# + cycles
    While apuSampleClock# >= CYCLES_PER_SAMPLE#
        apuSampleClock# = apuSampleClock# - CYCLES_PER_SAMPLE#
        MixAndWriteSample()
    Wend
End Function

Function StepFrameSequencer()
    If (apuFrameSeqStep And 1) = 0 Then
        If ch1LenEnable And ch1Len > 0 Then
            ch1Len = ch1Len - 1 : If ch1Len = 0 Then ch1Enabled = 0
        EndIf
        If ch2LenEnable And ch2Len > 0 Then
            ch2Len = ch2Len - 1 : If ch2Len = 0 Then ch2Enabled = 0
        EndIf
        If ch3LenEnable And ch3Len > 0 Then
            ch3Len = ch3Len - 1 : If ch3Len = 0 Then ch3Enabled = 0
        EndIf
        If ch4LenEnable And ch4Len > 0 Then
            ch4Len = ch4Len - 1 : If ch4Len = 0 Then ch4Enabled = 0
        EndIf
    EndIf
    
    If apuFrameSeqStep = 2 Or apuFrameSeqStep = 6 Then
        If ch1SweepEnabled And ch1SweepPeriod > 0 Then
            ch1SweepTimer = ch1SweepTimer - 1
            If ch1SweepTimer <= 0 Then
                ch1SweepTimer = ch1SweepPeriod
                Local delta = ch1SweepFreq Shr ch1SweepShift
                Local newFreq = ch1SweepFreq + delta
                If ch1SweepDir Then newFreq = ch1SweepFreq - delta
                If newFreq > 2047 Then
                    ch1Enabled = 0
                ElseIf ch1SweepShift > 0 And newFreq >= 0 Then
                    ch1SweepFreq = newFreq
                    ch1Freq = newFreq
                EndIf
            EndIf
        EndIf
    EndIf
    
    If apuFrameSeqStep = 7 Then
        If ch1EnvPeriod > 0 Then
            ch1EnvTimer = ch1EnvTimer - 1
            If ch1EnvTimer <= 0 Then
                ch1EnvTimer = ch1EnvPeriod
                If ch1EnvDir And ch1Vol < 15 Then ch1Vol = ch1Vol + 1
                If (Not ch1EnvDir) And ch1Vol > 0 Then ch1Vol = ch1Vol - 1
            EndIf
        EndIf
        If ch2EnvPeriod > 0 Then
            ch2EnvTimer = ch2EnvTimer - 1
            If ch2EnvTimer <= 0 Then
                ch2EnvTimer = ch2EnvPeriod
                If ch2EnvDir And ch2Vol < 15 Then ch2Vol = ch2Vol + 1
                If (Not ch2EnvDir) And ch2Vol > 0 Then ch2Vol = ch2Vol - 1
            EndIf
        EndIf
        If ch4EnvPeriod > 0 Then
            ch4EnvTimer = ch4EnvTimer - 1
            If ch4EnvTimer <= 0 Then
                ch4EnvTimer = ch4EnvPeriod
                If ch4EnvDir And ch4Vol < 15 Then ch4Vol = ch4Vol + 1
                If (Not ch4EnvDir) And ch4Vol > 0 Then ch4Vol = ch4Vol - 1
            EndIf
        EndIf
    EndIf
    
    apuFrameSeqStep = (apuFrameSeqStep + 1) And 7
End Function

Function MixAndWriteSample()
    If sampleWriteIdx >= SAMPLES_PER_FRAME Then Return
    
    Local s1 = 0, s2 = 0, s3 = 0, s4 = 0
    If ch1Enabled Then
        If dutyTable(ch1Duty, ch1DutyPos) Then s1 = ch1Vol Else s1 = -ch1Vol
    EndIf
    If ch2Enabled Then
        If dutyTable(ch2Duty, ch2DutyPos) Then s2 = ch2Vol Else s2 = -ch2Vol
    EndIf
    If ch3Enabled And ch3VolShift > 0 Then
        Local wByte = PeekByte(memBank, $FF30 + (ch3Pos Shr 1))
        Local nib = (wByte Shr 4) And $0F
        If (ch3Pos And 1) Then nib = wByte And $0F
        s3 = ((nib Shr (ch3VolShift - 1)) - 8)
    EndIf
    If ch4Enabled Then
        If (ch4Lfsr And 1) = 0 Then s4 = ch4Vol Else s4 = -ch4Vol
    EndIf
    
    Local nr50 = PeekByte(memBank, $FF24)
    Local nr51 = PeekByte(memBank, $FF25)
    Local leftMix = 0, rightMix = 0
    
    If (nr51 And $10) Then leftMix = leftMix + s1
    If (nr51 And $20) Then leftMix = leftMix + s2
    If (nr51 And $40) Then leftMix = leftMix + s3
    If (nr51 And $80) Then leftMix = leftMix + s4
    
    If (nr51 And $01) Then rightMix = rightMix + s1
    If (nr51 And $02) Then rightMix = rightMix + s2
    If (nr51 And $04) Then rightMix = rightMix + s3
    If (nr51 And $08) Then rightMix = rightMix + s4
    
    Local leftVol  = ((nr50 Shr 4) And 7) + 1
    Local rightVol = (nr50 And 7) + 1
    
    Local pcmL = leftMix * leftVol * 64
    Local pcmR = rightMix * rightVol * 64
    If pcmL > 32767 Then pcmL = 32767 ElseIf pcmL < -32768 Then pcmL = -32768
    If pcmR > 32767 Then pcmR = 32767 ElseIf pcmR < -32768 Then pcmR = -32768
    
    Local offset = 32 + (sampleWriteIdx Shl 2)
    PokeShort waveHdrBank(curAudioBuf), offset, pcmL And $FFFF
    PokeShort waveHdrBank(curAudioBuf), offset + 2, pcmR And $FFFF
    sampleWriteIdx = sampleWriteIdx + 1
End Function

Function FlushAudioFrame()
    While sampleWriteIdx < SAMPLES_PER_FRAME
        MixAndWriteSample()
    Wend
    
    Local attempts = 0
    While (PeekInt(waveHdrBank(curAudioBuf), 16) And WHDR_DONE) = 0
        curAudioBuf = (curAudioBuf + 1) Mod NUM_AUDIO_BUFS
        attempts = attempts + 1
        If attempts >= NUM_AUDIO_BUFS Then
            sampleWriteIdx = 0
            Return
        EndIf
    Wend
    
    BindAndSubmitBuffer(curAudioBuf)
    
    curAudioBuf = (curAudioBuf + 1) Mod NUM_AUDIO_BUFS
    sampleWriteIdx = 0
End Function