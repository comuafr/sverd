; Hand-written IR for nbody.sverd, as sverdc is meant to emit it (plan §7).

define internal void @accel(ptr noalias readonly %x, i64 %x.n, ptr noalias readonly %y, i64 %y.n,
                            ptr noalias readonly %z, i64 %z.n, ptr noalias readonly %m, i64 %m.n,
                            ptr noalias %ax, i64 %ax.n, ptr noalias %ay, i64 %ay.n,
                            ptr noalias %az, i64 %az.n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %x.n, i64 0)
  br label %ihead

ihead:
  %i = phi i64 [ 0, %entry ], [ %i.next, %ilatch ]
  %imore = icmp ult i64 %i, %cnt
  br i1 %imore, label %jhead, label %exit

jhead:
  %j = phi i64 [ 0, %ihead ], [ %j.next, %jbody ]
  %sx = phi double [ 0.0, %ihead ], [ %sx.next, %jbody ]
  %sy = phi double [ 0.0, %ihead ], [ %sy.next, %jbody ]
  %sz = phi double [ 0.0, %ihead ], [ %sz.next, %jbody ]
  %jmore = icmp ult i64 %j, %cnt
  br i1 %jmore, label %jbody, label %ilatch

jbody:
  ; dx = x[j] - x[i]
  %pxj = getelementptr inbounds double, ptr %x, i64 %j
  %xj = load double, ptr %pxj, align 8, !tbaa !10
  %pxi = getelementptr inbounds double, ptr %x, i64 %i
  %xi = load double, ptr %pxi, align 8, !tbaa !10
  %dx = fsub contract double %xj, %xi
  ; dy = y[j] - y[i]
  %pyj = getelementptr inbounds double, ptr %y, i64 %j
  %yj = load double, ptr %pyj, align 8, !tbaa !10
  %pyi = getelementptr inbounds double, ptr %y, i64 %i
  %yi = load double, ptr %pyi, align 8, !tbaa !10
  %dy = fsub contract double %yj, %yi
  ; dz = z[j] - z[i]
  %pzj = getelementptr inbounds double, ptr %z, i64 %j
  %zj = load double, ptr %pzj, align 8, !tbaa !10
  %pzi = getelementptr inbounds double, ptr %z, i64 %i
  %zi = load double, ptr %pzi, align 8, !tbaa !10
  %dz = fsub contract double %zj, %zi
  ; r2 = dx*dx + dy*dy + dz*dz + EPS2
  %dx2 = fmul contract double %dx, %dx
  %dy2 = fmul contract double %dy, %dy
  %q0 = fadd contract double %dx2, %dy2
  %dz2 = fmul contract double %dz, %dz
  %q1 = fadd contract double %q0, %dz2
  %r2 = fadd contract double %q1, 1.000000e-06
  ; f = m[j] / (r2 * sqrt(r2))
  %pmj = getelementptr inbounds double, ptr %m, i64 %j
  %mj = load double, ptr %pmj, align 8, !tbaa !10
  %r = call contract double @llvm.sqrt.f64(double %r2)
  %r3 = fmul contract double %r2, %r
  %f = fdiv contract double %mj, %r3
  %fx = fmul contract double %f, %dx
  %sx.next = fadd reassoc nsz contract double %sx, %fx
  %fy = fmul contract double %f, %dy
  %sy.next = fadd reassoc nsz contract double %sy, %fy
  %fz = fmul contract double %f, %dz
  %sz.next = fadd reassoc nsz contract double %sz, %fz
  %j.next = add nuw nsw i64 %j, 1
  br label %jhead, !llvm.loop !3

ilatch:
  %pax = getelementptr inbounds double, ptr %ax, i64 %i
  store double %sx, ptr %pax, align 8, !tbaa !10
  %pay = getelementptr inbounds double, ptr %ay, i64 %i
  store double %sy, ptr %pay, align 8, !tbaa !10
  %paz = getelementptr inbounds double, ptr %az, i64 %i
  store double %sz, ptr %paz, align 8, !tbaa !10
  %i.next = add nuw nsw i64 %i, 1
  br label %ihead, !llvm.loop !5

exit:
  ret void
}

define void @k_nbody(i64 %n, ptr %x, ptr %y, ptr %z, ptr %m, ptr %ax, ptr %ay, ptr %az) #0 {
entry:
  call void @accel(ptr %x, i64 %n, ptr %y, i64 %n, ptr %z, i64 %n, ptr %m, i64 %n,
                   ptr %ax, i64 %n, ptr %ay, i64 %n, ptr %az, i64 %n)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)
declare double @llvm.sqrt.f64(double)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
!5 = distinct !{!5, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
