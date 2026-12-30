// Hand a file to another app through the plumb dispatcher (SolarOS's plumb
// service). `path:` resolves next to this script, as loadFile() finds files,
// so this hands its own source to the editor. The dispatcher routes the
// message by `to:`; without it, by the extension table and `url:` schemes.
// Edit launches by command line, so the message carries `focus: yes`; a
// message without it stages for a target with an open-file directory and
// does not take the display.
int main()
{
    if (!plumbAvailable())
    {
        printfln("plumb: not available on this firmware");
        return 1;
    }
    if (plumb("to: edit\npath: plumb.sc\nfocus: yes\n"))
        printfln("plumb: handed plumb.sc to edit");
    else
        printfln("plumb: the dispatcher did not take the message");
    return 0;
}
