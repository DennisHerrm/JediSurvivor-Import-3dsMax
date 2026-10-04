-- ============================================================
--  JSImport.mcr - Menue "Jedi Survivor Tool"
--    "Import Jedi Survivor"       das Figurenfenster   (JediCpp.showDialog)
--    "Jedi Survivor Animations"   das Animationsfenster (JediCpp.showAnimDialog)
-- ============================================================

macroScript JSImport_Open
    category:"Jedi Survivor Tool"
    buttonText:"Import Jedi Survivor"
    toolTip:"Star Wars Jedi: Survivor - import a character straight from the game"
(
    on execute do
    (
        local oJs = undefined
        try (if (JediCpp != undefined) then oJs = JediCpp) catch (oJs = undefined)
        if (oJs == undefined) then
            try (for i in getCoreInterfaces() where matchPattern (i as string) pattern:"*JediCpp*" do oJs = i) catch ()
        if (oJs != undefined) then
            oJs.showDialog()
        else
            messageBox "JSImport.dlu is not loaded.\n\nPlease run INSTALLIERE.bat again and restart 3ds Max." title:"Jedi Survivor Tool"
    )
)

macroScript JSImport_Anim
    category:"Jedi Survivor Tool"
    buttonText:"Jedi Survivor Animations"
    toolTip:"Star Wars Jedi: Survivor - load animations onto the character in the scene"
(
    on execute do
    (
        local oJs = undefined
        try (if (JediCpp != undefined) then oJs = JediCpp) catch (oJs = undefined)
        if (oJs == undefined) then
            try (for i in getCoreInterfaces() where matchPattern (i as string) pattern:"*JediCpp*" do oJs = i) catch ()
        if (oJs != undefined) then
            oJs.showAnimDialog()
        else
            messageBox "JSImport.dlu is not loaded.\n\nPlease run INSTALLIERE.bat again and restart 3ds Max." title:"Jedi Survivor Tool"
    )
)
