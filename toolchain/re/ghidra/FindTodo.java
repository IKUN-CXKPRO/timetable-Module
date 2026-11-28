import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.util.*;

public class FindTodo extends GhidraScript {
    public void run() throws Exception {
        String[] keys = {"todolist", "todo page", "todo list", "日程", "custom_repeat", "set_todolist_reminder_config"};
        PrintWriter w = new PrintWriter(new File("/tmp/todo_xrefs.txt"));
        Listing l = currentProgram.getListing();
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        Set<Address> fns = new LinkedHashSet<>();

        for (Data d : l.getDefinedData(true)) {
            Object v = d.getValue();
            if (!(v instanceof String)) continue;
            String s = (String) v;
            boolean hit = false;
            for (String k : keys) if (s.contains(k)) { hit = true; break; }
            if (!hit) continue;
            Address a = d.getAddress();
            w.println("DATA " + a + " : " + s.replace("\n", "\\n"));
            for (Reference r : rm.getReferencesTo(a)) {
                Function f = fm.getFunctionContaining(r.getFromAddress());
                w.println("   REF " + r.getFromAddress() + " -> " + (f == null ? "?" : f.getEntryPoint() + " " + f.getName()));
                if (f != null) fns.add(f.getEntryPoint());
            }
        }
        w.println("\n=== FUNCTIONS " + fns.size());
        for (Address a : fns) w.println("FN " + a + " " + fm.getFunctionAt(a).getName());
        w.close();

        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        PrintWriter out = new PrintWriter(new File("/tmp/todo_decomp.txt"));
        for (Address a : fns) {
            Function f = fm.getFunctionAt(a);
            out.println("\n/* ===== " + a + " " + f.getName() + " ===== */");
            DecompileResults r = di.decompileFunction(f, 60, monitor);
            if (r != null && r.decompileCompleted()) out.println(r.getDecompiledFunction().getC());
            else out.println("// decompile failed");
        }
        out.close();
        println("todo xrefs+decomp written, functions=" + fns.size());
    }
}
