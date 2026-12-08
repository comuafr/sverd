; Hand-written IR for integrate.sverd, as sverdc is meant to emit it (plan §7).
; The lambda has a unique type: its environment { f64 } is passed exploded
; (small Copy aggregate, plan §6.7) and its body is called directly.

define internal double @k_integrate.lambda0(double %env.k, double %x) #1 {
entry:
  %kx = fmul contract double %env.k, %x
  %r = fmul contract double %kx, %x
  ret double %r
}

; integrate<k_integrate.lambda0>
define internal double @integrate.lambda0(double %f.k, double %a, double %b, i64 %n) #1 {
entry:
  %d = fsub contract double %b, %a
  %nf = sitofp i64 %n to double
  %h = fdiv contract double %d, %nf
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %s = phi double [ 0.0, %entry ], [ %s.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %if = sitofp i64 %k to double
  %mid = fadd contract double %if, 5.000000e-01
  %off = fmul contract double %mid, %h
  %x = fadd contract double %a, %off
  %fx = call double @k_integrate.lambda0(double %f.k, double %x)
  %term = fmul contract double %fx, %h
  %s.next = fadd reassoc nsz contract double %s, %term
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !3

exit:
  ret double %s
}

define double @k_integrate(double %a, double %b, i64 %n, double %k) #0 {
entry:
  %r = call double @integrate.lambda0(double %k, double %a, double %b, i64 %n)
  ret double %r
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }
attributes #1 = { nounwind nosync nofree willreturn memory(none) }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
