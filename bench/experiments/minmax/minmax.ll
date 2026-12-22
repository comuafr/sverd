; Candidate lowerings of a floating-point max reduction (plan §3.11; docs/JOURNAL.md, point 7).
; check.py reports which ones the loop vectorizer accepts.

; plain fcmp ogt + select
define double @cmp_select(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %c = fcmp ogt double %xv, %m
  %m.next = select i1 %c, double %xv, double %m
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; fcmp nnan ogt + select nnan
define double @cmp_select_nnan(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %c = fcmp nnan ogt double %xv, %m
  %m.next = select nnan i1 %c, double %xv, double %m
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; fcmp nnan nsz ogt + select nnan nsz
define double @cmp_select_nnan_nsz(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %c = fcmp nnan nsz ogt double %xv, %m
  %m.next = select nnan nsz i1 %c, double %xv, double %m
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maxnum, no flags
define double @maxnum(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call double @llvm.maxnum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maxnum nnan
define double @maxnum_nnan(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call nnan double @llvm.maxnum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maxnum nnan nsz
define double @maxnum_nnan_nsz(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call nnan nsz double @llvm.maxnum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maximum, no flags
define double @maximum(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call double @llvm.maximum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maximum nnan nsz
define double @maximum_nnan_nsz(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call nnan nsz double @llvm.maximum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maximumnum, no flags
define double @maximumnum(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call double @llvm.maximumnum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

; llvm.maximumnum nsz
define double @maximumnum_nsz(ptr noalias readonly %x, i64 %n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %m = phi double [ 0xFFF0000000000000, %entry ], [ %m.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8
  %m.next = call nsz double @llvm.maximumnum.f64(double %m, double %xv)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !0

exit:
  ret double %m
}

declare i64 @llvm.smax.i64(i64, i64)
declare double @llvm.maxnum.f64(double, double)
declare double @llvm.maximum.f64(double, double)
declare double @llvm.maximumnum.f64(double, double)

attributes #0 = { nounwind }

!0 = distinct !{!0, !1}
!1 = !{!"llvm.loop.mustprogress"}
