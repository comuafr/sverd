; Hand-written IR for stencil.sverd, as sverdc is meant to emit it (plan §7).
; A rank-2 ColMajor view is (ptr noalias, extent0, extent1, lda).

define internal void @stencil(ptr noalias readonly %src, i64 %src.e0, i64 %src.e1, i64 %src.lda,
                              ptr noalias %dst, i64 %dst.e0, i64 %dst.e1, i64 %dst.lda) #0 {
entry:
  ; j in 1..(e1 - 1)
  %jhi = sub nsw i64 %src.e1, 1
  %jlen = sub nsw i64 %jhi, 1
  %jcnt = call i64 @llvm.smax.i64(i64 %jlen, i64 0)
  ; i in 1..(e0 - 1)
  %ihi = sub nsw i64 %src.e0, 1
  %ilen = sub nsw i64 %ihi, 1
  %icnt = call i64 @llvm.smax.i64(i64 %ilen, i64 0)
  br label %jhead

jhead:
  %kj = phi i64 [ 0, %entry ], [ %kj.next, %jlatch ]
  %jmore = icmp ult i64 %kj, %jcnt
  br i1 %jmore, label %jbody, label %exit

jbody:
  %j = add nuw nsw i64 %kj, 1
  br label %ihead

ihead:
  %ki = phi i64 [ 0, %jbody ], [ %ki.next, %ibody ]
  %imore = icmp ult i64 %ki, %icnt
  br i1 %imore, label %ibody, label %jlatch

ibody:
  %i = add nuw nsw i64 %ki, 1
  ; src[i-1, j]
  %im1 = sub nsw i64 %i, 1
  %c0 = mul nsw i64 %j, %src.lda
  %o0 = add nsw i64 %im1, %c0
  %p0 = getelementptr inbounds double, ptr %src, i64 %o0
  %v0 = load double, ptr %p0, align 8, !tbaa !10, !llvm.access.group !2
  ; src[i+1, j]
  %ip1 = add nsw i64 %i, 1
  %c1 = mul nsw i64 %j, %src.lda
  %o1 = add nsw i64 %ip1, %c1
  %p1 = getelementptr inbounds double, ptr %src, i64 %o1
  %v1 = load double, ptr %p1, align 8, !tbaa !10, !llvm.access.group !2
  ; src[i, j-1]
  %jm1 = sub nsw i64 %j, 1
  %c2 = mul nsw i64 %jm1, %src.lda
  %o2 = add nsw i64 %i, %c2
  %p2 = getelementptr inbounds double, ptr %src, i64 %o2
  %v2 = load double, ptr %p2, align 8, !tbaa !10, !llvm.access.group !2
  ; src[i, j+1]
  %jp1 = add nsw i64 %j, 1
  %c3 = mul nsw i64 %jp1, %src.lda
  %o3 = add nsw i64 %i, %c3
  %p3 = getelementptr inbounds double, ptr %src, i64 %o3
  %v3 = load double, ptr %p3, align 8, !tbaa !10, !llvm.access.group !2
  %t0 = fadd contract double %v0, %v1
  %t1 = fadd contract double %t0, %v2
  %t2 = fadd contract double %t1, %v3
  %r = fmul contract double %t2, 2.500000e-01
  ; dst[i, j]
  %cd = mul nsw i64 %j, %dst.lda
  %od = add nsw i64 %i, %cd
  %pd = getelementptr inbounds double, ptr %dst, i64 %od
  store double %r, ptr %pd, align 8, !tbaa !10, !llvm.access.group !2
  %ki.next = add nuw nsw i64 %ki, 1
  br label %ihead, !llvm.loop !3

jlatch:
  %kj.next = add nuw nsw i64 %kj, 1
  br label %jhead, !llvm.loop !5

exit:
  ret void
}

define void @k_stencil(i64 %nx, i64 %ny, ptr %a, ptr %b, i64 %sweeps) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %sweeps, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  call void @stencil(ptr %a, i64 %nx, i64 %ny, i64 %nx, ptr %b, i64 %nx, i64 %ny, i64 %nx)
  call void @stencil(ptr %b, i64 %nx, i64 %ny, i64 %nx, ptr %a, i64 %nx, i64 %ny, i64 %nx)
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !6

exit:
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!2 = distinct !{}
!3 = distinct !{!3, !1, !4}
!4 = !{!"llvm.loop.parallel_accesses", !2}
!5 = distinct !{!5, !1, !4}
!6 = distinct !{!6, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
