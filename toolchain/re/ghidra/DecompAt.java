import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class DecompAt extends GhidraScript {
    public void run() throws Exception {
        PrintWriter w = new PrintWriter(new File("/tmp/decomp_at.txt"));
        FunctionManager fm = currentProgram.getFunctionManager();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        for (String t : getScriptArgs()) {
            Address a = toAddr(t);
            Function f = fm.getFunctionContaining(a);
            if (f == null) { w.println("// no function at " + t); continue; }
            w.println("/* ===== " + f.getEntryPoint() + " " + f.getName() + " ===== */");
            DecompileResults r = di.decompileFunction(f, 90, monitor);
            if (r != null && r.decompileCompleted()) w.println(r.getDecompiledFunction().getC());
            else w.println("// decompile failed");
        }
        w.close();
        println("done");
    }
}
