import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;

public class FindCallers extends GhidraScript {
    public void run() throws Exception {
        String[] targets = getScriptArgs();
        PrintWriter w = new PrintWriter(new File("/tmp/callers.txt"));
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        for (String t : targets) {
            Address a = toAddr(t);
            w.println("=== " + t + " ===");
            int n = 0;
            for (Reference r : rm.getReferencesTo(a)) {
                if (!r.getReferenceType().isCall() && !r.getReferenceType().isJump()) continue;
                Function f = fm.getFunctionContaining(r.getFromAddress());
                w.println("  CALLER " + r.getFromAddress() + " " + r.getReferenceType()
                          + " in " + (f == null ? "?" : f.getEntryPoint() + " " + f.getName()));
                n++;
            }
            w.println("  total " + n);
        }
        w.close();
        println("callers written");
    }
}
