; Hand-written IR for spmv.sverd, as sverdc is meant to emit it (plan §7).

define internal void @spmv(ptr noalias readonly %rowptr, i64 %rowptr.n,
                           ptr noalias readonly %col, i64 %col.n,
                           ptr noalias readonly %val, i64 %val.n,
                           ptr noalias readonly %x, i64 %x.n,
                           ptr noalias %y, i64 %y.n) #0 {
entry:
  %icnt = call i64 @llvm.smax.i64(i64 %y.n, i64 0)
  br label %ihead

ihead:
  %i = phi i64 [ 0, %entry ], [ %i.next, %ilatch ]
  %imore = icmp ult i64 %i, %icnt
  br i1 %imore, label %ibody, label %exit

ibody:
  ; k in rowptr[i]..rowptr[i + 1]
  %plo = getelementptr inbounds i32, ptr %rowptr, i64 %i
  %lo32 = load i32, ptr %plo, align 4, !tbaa !12
  %lo = sext i32 %lo32 to i64
  %i1 = add nsw i64 %i, 1
  %phi = getelementptr inbounds i32, ptr %rowptr, i64 %i1
  %hi32 = load i32, ptr %phi, align 4, !tbaa !12
  %hi = sext i32 %hi32 to i64
  %klen = sub nsw i64 %hi, %lo
  %kcnt = call i64 @llvm.smax.i64(i64 %klen, i64 0)
  br label %khead

khead:
  %kk = phi i64 [ 0, %ibody ], [ %kk.next, %kbody ]
  %s = phi double [ 0.0, %ibody ], [ %s.next, %kbody ]
  %kmore = icmp ult i64 %kk, %kcnt
  br i1 %kmore, label %kbody, label %ilatch

kbody:
  %k = add nsw i64 %lo, %kk
  %pv = getelementptr inbounds double, ptr %val, i64 %k
  %v = load double, ptr %pv, align 8, !tbaa !10
  %pc = getelementptr inbounds i32, ptr %col, i64 %k
  %c32 = load i32, ptr %pc, align 4, !tbaa !12
  %c = sext i32 %c32 to i64
  %px = getelementptr inbounds double, ptr %x, i64 %c
  %xv = load double, ptr %px, align 8, !tbaa !10
  %vx = fmul contract double %v, %xv
  %s.next = fadd reassoc nsz contract double %s, %vx
  %kk.next = add nuw nsw i64 %kk, 1
  br label %khead, !llvm.loop !3

ilatch:
  %py = getelementptr inbounds double, ptr %y, i64 %i
  store double %s, ptr %py, align 8, !tbaa !10
  %i.next = add nuw nsw i64 %i, 1
  br label %ihead, !llvm.loop !5

exit:
  ret void
}

define void @k_spmv(i64 %nrows, ptr %rowptr, ptr %col, ptr %val, ptr %x, ptr %y) #0 {
entry:
  %pn = getelementptr inbounds i32, ptr %rowptr, i64 %nrows
  %nnz32 = load i32, ptr %pn, align 4, !tbaa !12
  %nnz = sext i32 %nnz32 to i64
  %rn = add nsw i64 %nrows, 1
  call void @spmv(ptr %rowptr, i64 %rn, ptr %col, i64 %nnz, ptr %val, i64 %nnz,
                  ptr %x, i64 %nrows, ptr %y, i64 %nrows)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
!5 = distinct !{!5, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
!11 = !{!"i32", !8, i64 0}
!12 = !{!11, !11, i64 0}
