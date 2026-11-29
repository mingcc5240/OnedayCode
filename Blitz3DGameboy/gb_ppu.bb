; gb_ppu.bb - 배경(BG), 윈도우(Window), OAM 스프라이트 렌더링 및 3D 텍스처 출력
; gb_ppu.bb - 배경(BG), 윈도우(Window), OAM 스프라이트 렌더링 및 선명한 3배 도트 출력
Global ppuCycles = 0
Global gbScreen = CreateImage(160, 144)
Global statIrqLine = 0
Dim frameBuf(159, 143)
Dim dmgPalette(3)
Dim bgColorIndex(159)

Function InitPPU()
    dmgPalette(0) = $FFE0F8D0
    dmgPalette(1) = $FF88C070
    dmgPalette(2) = $FF346856
    dmgPalette(3) = $FF081820
End Function


Function UpdatePPU(cycles)
    Local lcdc = PeekByte(memBank, $FF40)
    
    ; LCD가 꺼져 있을 때(Bit 7 = 0) 하드웨어 리셋 동작 처리
    If (lcdc And $80) = 0 Then
        ppuCycles = 0
        PokeByte(memBank, $FF44, 0) ; LY = 0
        Local offStat = (PeekByte(memBank, $FF41) And $FC) Or $80 ; Mode 0
        PokeByte(memBank, $FF41, offStat)
        statIrqLine = 0
        Return
    EndIf
    
    ppuCycles = ppuCycles + cycles
    Local ly = PeekByte(memBank, $FF44)
    
    ; 1) 스캔라인 완료 (456 사이클 경과) 처리
    If ppuCycles >= 456 Then
        ppuCycles = ppuCycles - 456
        
        ; 가시 영역(0~143) 스캔라인 렌더링
        If ly < 144 Then
            RenderScanline(ly)
        EndIf
        
        ly = ly + 1
        If ly = 144 Then
            ; VBlank 진입 -> VBlank 인터럽트 요청 (IF Bit 0)
            Local ifReg = PeekByte(memBank, $FF0F)
            PokeByte(memBank, $FF0F, ifReg Or $01)
        ElseIf ly > 153 Then
            ly = 0
        EndIf
        
        PokeByte(memBank, $FF44, ly)
    EndIf
    
    ; 2) 현재 사이클 위치에 따른 PPU Mode 결정 (0:HBlank, 1:VBlank, 2:OAM, 3:Transfer)
    Local mode = 0
    If ly >= 144 Then
        mode = 1
    ElseIf ppuCycles < 80 Then
        mode = 2
    ElseIf ppuCycles < 252 Then
        mode = 3
    Else
        mode = 0
    EndIf
    
    ; 3) STAT($FF41) 레지스터 갱신 및 STAT 인터럽트($0048) 체크
    Local stat = PeekByte(memBank, $FF41)
    Local lyc  = PeekByte(memBank, $FF45)
    
    ; Bit 2: LYC == LY 일치 플래그
    Local coincidence = 0
    If ly = lyc Then coincidence = $04
    
    stat = (stat And $F8) Or coincidence Or mode Or $80
    PokeByte(memBank, $FF41, stat)
    
    ; STAT 인터럽트 조건 체크 (OR 결합 후 Rising Edge에서만 IF Bit 1 세트)
    Local irqCond = 0
    If (coincidence <> 0) And ((stat And $40) <> 0) Then irqCond = 1 ; LYC=LY 인터럽트
    If (mode = 2) And ((stat And $20) <> 0) Then irqCond = 1         ; Mode 2 OAM 인터럽트
    If (mode = 1) And ((stat And $10) <> 0) Then irqCond = 1         ; Mode 1 VBlank 인터럽트
    If (mode = 0) And ((stat And $08) <> 0) Then irqCond = 1         ; Mode 0 HBlank 인터럽트
    
    If irqCond = 1 And statIrqLine = 0 Then
        Local curIf = PeekByte(memBank, $FF0F)
        PokeByte(memBank, $FF0F, curIf Or $02)
    EndIf
    statIrqLine = irqCond
End Function

Function RenderScanline(ly)
    Local lcdc = PeekByte(memBank, $FF40)
    Local scy  = PeekByte(memBank, $FF42)
    Local scx  = PeekByte(memBank, $FF43)
    Local wy   = PeekByte(memBank, $FF4A)
    Local wx   = PeekByte(memBank, $FF4B) - 7
    Local bgp  = PeekByte(memBank, $FF47)
    
    Local buf = ImageBuffer(gbScreen)
    LockBuffer buf
    
    Local bgEnable = lcdc And $01
    Local winEnable = ((lcdc And $20) <> 0) And (ly >= wy)
    Local dataBase = $8800 : Local signedId = True
    If (lcdc And $10) Then dataBase = $8000 : signedId = False
    
    Local x
    For x = 0 To 159
        If bgEnable = 0 Then
            bgColorIndex(x) = 0
            ;WritePixelFast x, ly, dmgPalette(0), buf
            frameBuf(x, ly) = dmgPalette(0)
        Else
            Local usingWin = winEnable And (x >= wx)
            Local mapBase, px, py
            
            If usingWin Then
                mapBase = $9800 : If (lcdc And $40) Then mapBase = $9C00
                px = x - wx
                py = ly - wy
            Else
                mapBase = $9800 : If (lcdc And $08) Then mapBase = $9C00
                px = (x + scx) And $FF
                py = (ly + scy) And $FF
            EndIf
            
            Local tileCol = px Shr 3
            Local tileRow = py Shr 3
            Local tileId  = PeekByte(memBank, mapBase + (tileRow Shl 5) + tileCol)
            
            Local tileAddr
            If signedId Then
                If tileId > 127 Then tileId = tileId - 256
                tileAddr = $9000 + (tileId * 16)
            Else
                tileAddr = $8000 + (tileId * 16)
            EndIf
            
            Local lineOffset = (py And 7) Shl 1
            Local byte1 = PeekByte(memBank, tileAddr + lineOffset)
            Local byte2 = PeekByte(memBank, tileAddr + lineOffset + 1)
            
            Local bitIdx = 7 - (px And 7)
            Local colorBit = (((byte2 Shr bitIdx) And 1) Shl 1) Or ((byte1 Shr bitIdx) And 1)
            bgColorIndex(x) = colorBit
            
            Local shade = (bgp Shr (colorBit Shl 1)) And $03
            ;WritePixelFast x, ly, dmgPalette(shade), buf
            frameBuf(x, ly) = dmgPalette(shade)
        EndIf
    Next
    
    If (lcdc And $02) Then
        Local spriteHeight = 8
        If (lcdc And $04) Then spriteHeight = 16
        
        Local obp0 = PeekByte(memBank, $FF48)
        Local obp1 = PeekByte(memBank, $FF49)
        
        Local i
        For i = 39 To 0 Step -1
            Local oamAddr = $FE00 + (i Shl 2)
            Local sy = PeekByte(memBank, oamAddr) - 16
            Local sx = PeekByte(memBank, oamAddr + 1) - 8
            Local tileIdx = PeekByte(memBank, oamAddr + 2)
            Local attr = PeekByte(memBank, oamAddr + 3)
            
            If ly >= sy And ly < (sy + spriteHeight) Then
                Local palette = obp0
                If (attr And $10) Then palette = obp1
                
                Local xFlip = attr And $20
                Local yFlip = attr And $40
                Local bgPriority = attr And $80
                
                Local line = ly - sy
                If yFlip Then line = (spriteHeight - 1) - line
                If spriteHeight = 16 Then tileIdx = tileIdx And $FE
                
                Local sTileAddr = $8000 + (tileIdx * 16) + (line Shl 1)
                Local sByte1 = PeekByte(memBank, sTileAddr)
                Local sByte2 = PeekByte(memBank, sTileAddr + 1)
                
                Local pxOffset
                For pxOffset = 0 To 7
                    Local screenX = sx + pxOffset
                    If screenX >= 0 And screenX < 160 Then
                        Local sBitIdx = 7 - pxOffset
                        If xFlip Then sBitIdx = pxOffset
                        
                        Local sColorBit = (((sByte2 Shr sBitIdx) And 1) Shl 1) Or ((sByte1 Shr sBitIdx) And 1)
                        If sColorBit <> 0 Then
                            If (bgPriority = 0) Or (bgColorIndex(screenX) = 0) Then
                                Local sShade = (palette Shr (sColorBit Shl 1)) And $03
                                ;WritePixelFast screenX, ly, dmgPalette(sShade), buf
                                frameBuf(screenX, ly) = dmgPalette(sShade)
                            EndIf
                        EndIf
                    EndIf
                Next
            EndIf
        Next
    EndIf
    
    UnlockBuffer buf
End Function

Function PresentScreen()
    Local buf = BackBuffer()
    LockBuffer buf
    Local x, y, c, dx, dy
    For y = 0 To 143
        dy = y * 3
        For x = 0 To 159
            c = frameBuf(x, y)
            dx = x * 3
            WritePixelFast dx,     dy,     c, buf
            WritePixelFast dx + 1, dy,     c, buf
            WritePixelFast dx + 2, dy,     c, buf
            WritePixelFast dx,     dy + 1, c, buf
            WritePixelFast dx + 1, dy + 1, c, buf
            WritePixelFast dx + 2, dy + 1, c, buf
            WritePixelFast dx,     dy + 2, c, buf
            WritePixelFast dx + 1, dy + 2, c, buf
            WritePixelFast dx + 2, dy + 2, c, buf
        Next
    Next
    UnlockBuffer buf
End Function