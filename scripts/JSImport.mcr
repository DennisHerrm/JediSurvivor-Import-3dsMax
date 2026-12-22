-- ============================================================
--  JSImport.mcr - Menue "Jedi Tool" (Fallen Order + Survivor)
--    "Import Jedi"        das Figurenfenster   (JediCpp.showDialog)
--    "Jedi Animations"    das Animationsfenster (JediCpp.showAnimDialog)
--  Bis 0.1.0 hiessen Menue und Kategorie "Jedi Survivor Tool".
-- ============================================================

macroScript JSImport_Open
    category:"Jedi Tool"
    buttonText:"Import Jedi"
    toolTip:"Star Wars Jedi: Fallen Order / Survivor - import a character straight from the game"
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
            messageBox "JSImport.dlu is not loaded.\n\nPlease run INSTALLIERE.bat again and restart 3ds Max." title:"Jedi Tool"
    )
)

macroScript JSImport_Anim
    category:"Jedi Tool"
    buttonText:"Jedi Animations"
    toolTip:"Star Wars Jedi: Fallen Order / Survivor - load animations onto the character in the scene"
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
            messageBox "JSImport.dlu is not loaded.\n\nPlease run INSTALLIERE.bat again and restart 3ds Max." title:"Jedi Tool"
    )
)
