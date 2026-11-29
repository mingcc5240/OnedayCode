; gb_mmu.bb - 64KB 주소 공간, ROM 로딩, OAM DMA 및 I/O 매핑
Global memBank = CreateBank(65536)
Global romBank
Global joypadState = $FF
Global joypadSelect = $30

Function LoadROM(filename$)
    Local file = ReadFile(filename$)
    If Not file Then RuntimeError "ROM 파일을 찾을 수 없습니다: " + filename$
    
    Local size = FileSize(filename$)
    If size <= 0 Then
        CloseFile file
        RuntimeError "유효하지 않은 ROM 파일입니다: " + filename$
    EndIf
    
    romBank = CreateBank(size)
    ReadBytes(romBank, file, 0, size)
    CloseFile file
    
    ; 32KB 미만 롬(16KB 등) 로딩 시 Bank 범위 초과 방지
    Local copySize = size
    If copySize > 32768 Then copySize = 32768
    CopyBank(romBank, 0, memBank, 0, copySize)
    
    ; 부트롬 스킵 후 초기 하드웨어(PPU + APU) 레지스터 세팅
    PokeByte(memBank, $FF40, $91) ; LCDC
    PokeByte(memBank, $FF41, $85) ; STAT (초기 모드 1, LYC=LY 플래그)
    PokeByte(memBank, $FF45, $00) ; LYC
    PokeByte(memBank, $FF47, $FC) ; BGP
    PokeByte(memBank, $FF48, $FF) ; OBP0
    PokeByte(memBank, $FF49, $FF) ; OBP1
    PokeByte(memBank, $FF24, $77) ; NR50 마스터 볼륨 최대
    PokeByte(memBank, $FF25, $F3) ; NR51 채널 패닝
    PokeByte(memBank, $FF26, $F1) ; NR52 사운드 마스터 ON
    PokeByte(memBank, $FFFF, $00) ; IE
End Function

Function ReadMem(addr)
    addr = addr And $FFFF
    
    If addr = $FF00 Then
        Local res = joypadSelect Or $C0
        If (joypadSelect And $10) = 0 Then
            res = res Or ((joypadState Shr 4) And $0F)
        ElseIf (joypadSelect And $20) = 0 Then
            res = res Or (joypadState And $0F)
        Else
            res = res Or $0F
        EndIf
        Return res
    EndIf
    
    Return PeekByte(memBank, addr)
End Function

Function WriteMem(addr, val)
    addr = addr And $FFFF
    val = val And $FF
    
    If addr < $8000 Then Return
    
    If addr >= $E000 And addr <= $FDFF Then
        PokeByte(memBank, addr - $2000, val)
        Return
    EndIf
    
    If addr = $FF00 Then
        joypadSelect = val And $30
        Return
    EndIf
    
    If addr = $FF04 Then
        PokeByte(memBank, $FF04, 0)
        Return
    EndIf
    
    If addr = $FF07 Then
        PokeByte(memBank, $FF07, val And $07)
        Return
    EndIf
    
    If addr = $FF0F Then
        PokeByte(memBank, $FF0F, val Or $E0)
        Return
    EndIf

    ; STAT 레지스터 ($FF41) 쓰기 보호: 하위 3비트(0~2)는 PPU 전용 읽기 전용 비트
    If addr = $FF41 Then
        Local curStat = PeekByte(memBank, $FF41) And $07
        PokeByte(memBank, $FF41, (val And $F8) Or curStat Or $80)
        Return
    EndIf
    
    ; APU 사운드 레지스터 ($FF10 ~ $FF26) 쓰기 후킹
    If addr >= $FF10 And addr <= $FF26 Then
        WriteAPURegister(addr, val)
        Return
    EndIf
    
    ; OAM DMA 전송 ($FF46)
    If addr = $FF46 Then
        Local src = val Shl 8
        Local i
        For i = 0 To 159
            PokeByte(memBank, $FE00 + i, ReadMem(src + i))
        Next
        Return
    EndIf
    
    PokeByte(memBank, addr, val)
End Function