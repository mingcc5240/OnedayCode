; main.bb - Blitz3D 게임보이 에뮬레이터 메인 실행기 (480x432 3배 확대)
;Graphics3D 480, 432, 32, 2
Graphics 640, 480,32, 2
SetBuffer BackBuffer()

Include "gb_mmu.bb"
Include "gb_cpu.bb"
Include "gb_ppu.bb"
Include "gb_apu.bb"

InitPPU()
InitAPU()
LoadROM("Tetris.gb")

Const CYCLES_PER_FRAME = 70224
Global divCycles = 0
Global vblankCount = 0
Local frameTimer = CreateTimer(60)

; 메인 루프 위
Global fpsCount = 0
Global fpsTimer = MilliSecs()

While Not KeyHit(1) ; ESC 종료
    UpdateJoypad()
    
    Local cyclesThisFrame = 0
    While cyclesThisFrame < CYCLES_PER_FRAME
        Local c = StepCPU()
        UpdateTimers(c)
        UpdatePPU(c)
        UpdateAPU(c)
        HandleInterrupts()
        cyclesThisFrame = cyclesThisFrame + c
    Wend
    
    FlushAudioFrame()
    PresentScreen()
   ; Flip False
   ; WaitTimer(frameTimer)
   ;AppTitle "PC:$" + Right$(Hex$(regPC), 4) + " LCDC:$" + Right$(Hex$(PeekByte(memBank, $FF40)), 2) + " LY:" + PeekByte(memBank, $FF44) + " IE:$" + Right$(Hex$(PeekByte(memBank, $FFFF)), 2)
   ;AppTitle "PC:$" + Right$(Hex$(regPC), 4) + " HRAM:$" + Right$(Hex$(PeekByte(memBank, $FF80)), 2) + " CNT:$" + Right$(Hex$(PeekByte(memBank, $FFB6)), 2) + " IF:$" + Right$(Hex$(PeekByte(memBank, $FF0F)), 2) + " PTR:" + GetBankAddress(hWaveOutBank)
   ;Local code$ = ""
   ; Local k
   ; For k = $02E8 To $02F7
   ;     code$ = code$ + Right$(Hex$(PeekByte(memBank, k)), 2) + " "
   ; Next
   ; AppTitle code$ + "| A6:$" + Right$(Hex$(PeekByte(memBank, $FFA6)), 2) + " A7:$" + Right$(Hex$(PeekByte(memBank, $FFA7)), 2)
   ; AppTitle "VB:" + vblankCount + " PC:" + Right$(Hex$(regPC), 4) + " IME:" + ime + " IE:" + Right$(Hex$(PeekByte(memBank,$FFFF)), 2) + " IF:" + Right$(Hex$(PeekByte(memBank,$FF0F)), 2) + " A6:" + Right$(Hex$(PeekByte(memBank,$FFA6)), 2) + " 85:" + Right$(Hex$(PeekByte(memBank,$FF85)), 2)
   
    ; 메인 루프 내부 (기존 AppTitle 줄 대체)
	fpsCount = fpsCount + 1
	If MilliSecs() - fpsTimer >= 1000 Then
    			AppTitle "Blitz3D GameBoy - FPS: " + fpsCount
    			fpsCount = 0
    		fpsTimer = MilliSecs()
	EndIf


    Flip False
    WaitTimer(frameTimer)
Wend

ShutdownAPU()
End

Global timaCycles = 0

Function UpdateTimers(cycles)
    ; 1) DIV 레지스터 ($FF04) - 256 CPU 사이클마다 1 증가
    divCycles = divCycles + cycles
    While divCycles >= 256
        divCycles = divCycles - 256
        Local divVal = (PeekByte(memBank, $FF04) + 1) And $FF
        PokeByte(memBank, $FF04, divVal)
    Wend
    
    ; 2) TIMA ($FF05) / TMA ($FF06) / TAC ($FF07) 타이머 및 $0050 인터럽트
    Local tac = PeekByte(memBank, $FF07)
    If (tac And $04) <> 0 Then
        Local freqCycles = 1024
        Select (tac And $03)
            Case 0 : freqCycles = 1024
            Case 1 : freqCycles = 16
            Case 2 : freqCycles = 64
            Case 3 : freqCycles = 256
        End Select
        
        timaCycles = timaCycles + cycles
        While timaCycles >= freqCycles
            timaCycles = timaCycles - freqCycles
            Local tima = PeekByte(memBank, $FF05) + 1
            If tima > $FF Then
                ; 오버플로우 시 TMA($FF06) 재로드 및 Timer 인터럽트(IF Bit 2) 요청
                PokeByte(memBank, $FF05, PeekByte(memBank, $FF06))
                Local ifReg = PeekByte(memBank, $FF0F)
                PokeByte(memBank, $FF0F, ifReg Or $04)
            Else
                PokeByte(memBank, $FF05, tima)
            EndIf
        Wend
    EndIf
End Function

Function UpdateJoypad()
    joypadState = $FF
    If KeyDown(205) Then joypadState = joypadState And (~$10) ; Right
    If KeyDown(203) Then joypadState = joypadState And (~$20) ; Left
    If KeyDown(200) Then joypadState = joypadState And (~$40) ; Up
    If KeyDown(208) Then joypadState = joypadState And (~$80) ; Down
    
    If KeyDown(44)  Then joypadState = joypadState And (~$01) ; Z -> A
    If KeyDown(45)  Then joypadState = joypadState And (~$02) ; X -> B
    If KeyDown(54)  Then joypadState = joypadState And (~$04) ; RShift -> Select
    If KeyDown(28)  Then joypadState = joypadState And (~$08) ; Enter -> Start
End Function

Function HandleInterrupts()
    Local ie = PeekByte(memBank, $FFFF)
    Local ifReg = PeekByte(memBank, $FF0F)
    Local fired = ie And ifReg And $1F
    If fired = 0 Then Return
    
    halted = 0
    If ime = 0 Then Return
    
    Local i
    For i = 0 To 4
        Local mask = 1 Shl i
        If (fired And mask) Then
            If i = 0 Then vblankCount = vblankCount + 1 
            ime = 0
            PokeByte(memBank, $FF0F, ifReg And (~mask))
            PushWord(regPC)
            regPC = $0040 + (i * 8)
            Return
        EndIf
    Next
End Function
