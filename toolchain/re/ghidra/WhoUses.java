import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;

public class WhoUses extends GhidraScript {
    public void run() throws Exception {
        PrintWriter w = new PrintWriter(new File("/tmp/whouses.txt"));
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        for (String t : getScriptArgs()) {
            Address a = toAddr(t);
            w.println("=== " + t + " ===");
            Function owner = fm.getFunctionContaining(a);
            w.println("  owner fn: " + (owner == null ? "none" : owner.getEntryPoint() + " " + owner.getName()));
            int n = 0;
            for (Reference r : rm.getReferencesTo(a)) {
                Function f = fm.getFunctionContaining(r.getFromAddress());
                w.println("  REF " + r.getFromAddress() + " " + r.getReferenceType()
                          + " in " + (f == null ? "?" : f.getEntryPoint()));
                n++;
            }
            w.println("  refs " + n);
        }
        w.close();
        println("done");
    }
}
